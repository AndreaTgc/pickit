#define IDM_API static inline /* inline is required to avoid unused func warn */
#define IDM_DEBUG_BUILD /* Required since we use assert with side effects */
#define IDIOM_IMPLEMENTATION
#include "idiom.h"

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

/*
** This tool can take a set of optional command line flags that are meant to be
** used to modify how the tool behaves and looks.
** We currently support only short form names for these flags and the usage for
** each one of them can be seen by providing the -h flag when you run the tool
** (or just simply look at the help string definition below)
*/
#define ARGSSTR "hdbw:f:s:"
#define HELPSTR                                                                \
  "pickit - a simple dmenu style picker built with SDL3\n"                     \
  "usage: pickit -<flags>\n"                                                   \
  "flags:\n"                                                                   \
  "-h   displays the help string on the console and returns right after\n"     \
  "-d   disables the window decorations\n"                                     \
  "-b   disables the search bar and textual input\n"                           \
  "-f   font path for the .ttf font to load inside the UI\n"                   \
  "-s   specifices the font size (integer > 0)\n"                              \
  "-w   expects a string of format <width>x<height> (integers > 0)\n"

#ifndef MAX_INPUT_BYTES
  #define MAX_INPUT_BYTES (64 * 1024)
#endif /* MAX_INPUT_BYTES */

#ifndef MAX_INPUT_ENTRIES 
  #define MAX_INPUT_ENTRIES (1024)
#endif /* MAX_INPUT_ENTRIES */

#ifndef MAX_QUERY_LENGTH
  #define MAX_QUERY_LENGTH (128)
#endif /* MAX_QUERY_LENGTH */

/*
** We use a scratch buffer provided by idiom.h to make a small prompt inside the
** UI. If you want to have a very big query length limit we have to make sure
** that the library's scratch buffer is big enough.
** If this isn't true, you have to write the following at the top of this file
** before including idiom.h
** #define IDM_SCRATCH_FORMATTED_STR_BUFSIZE (xxxxx)
** where xxxxx is a value that is big enough for your query
*/
#if IDM_SCRATCH_FORMATTED_STR_BUFSIZE <= MAX_QUERY_LENGTH + 2
  #error scratch buffer not big enough for the query formatting
#endif

/*
** This struct basically holds the entire runtime state of the tool, each field
** is set during the setup and used for the UI rendering after the entries have
** been loaded from stdin.
** The default values for some of these fields are provided via the function
** set_default_g_state_values.
*/
static struct {
  /*
  ** These fields are used by the SDL3 and SDL3_ttf libraries for rendering.
  ** They take care of window handling and font rendering for the most part and
  ** their lifetime lasts basically the entire program.
  */
  SDL_Window *window;
  SDL_Renderer *renderer;
  TTF_TextEngine *text_eng;
  TTF_Font *font;

  /*
  ** These fields are used to gather the custom font provided by the user (this
  ** is optional) and the font size that can be set with the CLI flag.
  ** when font_path is NULL we load the default font.
  */
  const char *font_path;
  size_t font_size;

  /*
  ** These fields hold the theme for the UI. Currently the theme is fixed and
  ** set at startup.
  ** TODO(andrea): allow custom themes via CLI (maybe -t <color>:<color>...)
  */
  SDL_Color bg_color;
  SDL_Color text_color; 
  SDL_Color box_color;
  SDL_Color sel_box_color;
  SDL_Color accent_color;
  SDL_Color bar_color;
  SDL_Color border_color;

  /*
  ** These are the first window parameters that can be overridden via the CLI
  ** flags. We use these to compute the secondary ones that define the spacing
  ** and other values that are meant to make the UI readable with many different
  ** window size values
  */
  int window_width, window_height;
  int disable_search_bar, disable_decorations;

  /*
  ** These are the values that we calculate starting from the ones above. The
  ** calculation is currently fixed because it works for my use cases but maybe
  ** in the future i'll allow for some CSS styling of some sort.
  */
  float padding;
  float spacing;
  float row_gap;
  float row_height;

  /*
  ** We hold a fixed max amount of raw input that comes from stdin and split it
  ** into multiple entries. These entries are then matched against the query in
  ** order to perform the search.
  ** The selected_entry is reset to 0 if the user has performed some changes to
  ** the query (this way they always point to the "best" one)
  */
  char raw_input[MAX_INPUT_BYTES];
  IDM_StringView entries[MAX_INPUT_ENTRIES];
  size_t entries_count;
  size_t selected_entry;
  char query[MAX_QUERY_LENGTH + 1];
  size_t query_length;
  size_t scroll_offset;

  /*
  ** These values are computed based on the string similarity for each entry and
  ** define the rendering order across the window (most similar at the top).
  */
  size_t similarity_scores[MAX_INPUT_ENTRIES];
  size_t ordered_entries[MAX_INPUT_ENTRIES];
} g_state;

/*
** The default font is loaded as an array of bytes that is generated from the
** DejavuSans directory (see the font and licenses directories)
** We use this as a fallback for when the user doesn't provide their own font
** path via the command line.
** If you wish to modify the default font for your own version of pickit, just
** take another ttf font of your liking and generate the array of bytes from it.
** After that you just have to modify the include directive below to get your
** generated bytes.
*/
static const unsigned char dejavu_sans_ttf_arr[] = {
  /*
  ** This macro is needed simply because clangd gets absurdly slow when you are
  ** including very big files (like a ttf font) so during development we just
  ** have this define set in compile_commands.txt and avoid the slowdown.
  ** during compilation we actually include the file.
  */
#ifdef PICKIT_NOT_COMPILING
  0
#else
  #include "dejavu_font_bytes.inc"
#endif
};

#define DEJAVU_SANS_LEN IDM_ARRLEN(dejavu_sans_ttf_arr)

/*
** These macros are simply used to avoid writing the long functions over and
** over since we always use the same renderer and i do not want to expand the
** color fields every single time.
*/
#define SET_C(c) SDL_SetRenderDrawColor(g_state.renderer, c.r, c.g, c.b, c.a)
#define SET_TC(t, c) TTF_SetTextColor(t, (c).r, (c).g, (c).b, (c).a)

/*
** Prepares the default values for the global state, these are used unless they
** are modified using CLI flags
** The color values are set to match my own environment but you can modify them
** to do the same.
*/
static void set_default_g_state_values(void)
{
  g_state.window_width  = 800;
  g_state.window_height = 600;
  g_state.font_size     = 20;
  g_state.bg_color      = (SDL_Color) {  22,  20,  29, SDL_ALPHA_OPAQUE };
  g_state.text_color    = (SDL_Color) { 217, 212, 227, SDL_ALPHA_OPAQUE };
  g_state.box_color     = (SDL_Color) {  31,  28,  42, SDL_ALPHA_OPAQUE };
  g_state.sel_box_color = (SDL_Color) {  46,  42,  61, SDL_ALPHA_OPAQUE };
  g_state.accent_color  = (SDL_Color) { 240, 163,  94, SDL_ALPHA_OPAQUE };
  g_state.bar_color     = (SDL_Color) { 240, 163,  94, SDL_ALPHA_OPAQUE };
  g_state.border_color  = (SDL_Color) { 240, 163,  94, SDL_ALPHA_OPAQUE };

  for (size_t i = 0; i < MAX_INPUT_ENTRIES; i++) {
    g_state.ordered_entries[i] = i;
  }
}

/*
** Parses the font size parameter coming from the command line. It expects a non
** negative integer.
*/
static IDM_ErrorCode parse_font_size_arg(const char *sizestr)
{
  IDM_ASSERT(sizestr); 
  int fsz;
  IDM_StringView sv = idm_string_view_from_cstr(sizestr);
  if (idm_string_view_to_int(sv, &fsz) != IDM_ERROR_NONE || fsz <= 0) {
    return IDM_ERROR_PARSING;
  }
  g_state.font_size = fsz;
  return IDM_ERROR_NONE;
}

/*
** Parses the window parameters that come from the command line.
** The string is formatted in the following way:
** <width_value>x<height_value>
** where width_value and height_value have to be non negative integer values.
** If the parsing of this string fails, the program doesn't load the entries and
** reports the error to the user (see main)
*/
static IDM_ErrorCode parse_window_size_arg(const char *winstr)
{
  IDM_ASSERT(winstr);
  int height, width;
  IDM_StringView sv = idm_string_view_from_cstr(winstr);
  IDM_StringView wv = idm_string_view_chop_left(&sv, 'x');
  IDM_StringView hv = idm_string_view_trim(sv);

  if (idm_string_view_to_int(wv, &width)  != IDM_ERROR_NONE || width  <= 0 ||
      idm_string_view_to_int(hv, &height) != IDM_ERROR_NONE || height <= 0) {
    return IDM_ERROR_PARSING; 
  }

  g_state.window_width  = width;
  g_state.window_height = height;

  return IDM_ERROR_NONE;
}

/*
** Computes the UI layout based on the parameters that can be modified by the
** user (window width, height and font size)
** This is done to try to render a user interface that is usable even with weird
** values provided by the user.
*/
static void compute_ui_layout(void)
{
  g_state.padding    = g_state.window_width * 0.025f;
  g_state.spacing    = g_state.font_size * 0.4f;
  g_state.row_height = g_state.font_size * 1.5f;
  g_state.row_gap    = g_state.spacing * 0.5f;
}

/*
** Sets up everything related to SDL, from initialization to font loading, it
** returns 1 on success and 0 on failure.
** Already reports the cause of the failure to stderr so the caller doesn't have
** to.
*/
static int setup_sdl_context(void)
{
  SDL_WindowFlags wfl = SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_ALWAYS_ON_TOP |
    SDL_WINDOW_MOUSE_FOCUS;
  if (g_state.disable_decorations) { wfl |= SDL_WINDOW_BORDERLESS; }

  if (!SDL_Init(SDL_INIT_VIDEO)) {
    fprintf(stderr, "[pickit err] could not initialize SDL3 video: %s\n",
        SDL_GetError());
    return 0;
  }

  if (!TTF_Init()) {
    fprintf(stderr, "[pickit err] could not initialize SDL3 TTF: %s\n",
        SDL_GetError());
    return 0;
  }

  g_state.window = SDL_CreateWindow("pickit", g_state.window_width,
      g_state.window_height, wfl);

  if (!g_state.window) {
    fprintf(stderr, "[pickit err] could not initialize SDL3 window: %s\n",
        SDL_GetError());
    return 0;
  }

  if (!(g_state.renderer = SDL_CreateRenderer(g_state.window, NULL))) {
    fprintf(stderr, "[pickit err] could not initialize SDL3 renderer: %s\n",
        SDL_GetError());
    return 0;
  }

  if (!(g_state.text_eng = TTF_CreateRendererTextEngine(g_state.renderer))) {
    fprintf(stderr, "[pickit err] could not initialize SDL3 text engine: %s\n",
        SDL_GetError());
    return 0;
  }

  if (g_state.font_path) {
    g_state.font = TTF_OpenFont(g_state.font_path, (float)g_state.font_size);
  } else {
    /*
    ** If the user doesn't provide their own font, we load default font that is
    ** provided inside the source code, we geenrate a simple array from the
    ** dejavu-sans font and we load it via SDL
    */
    SDL_IOStream *stream = SDL_IOFromConstMem(dejavu_sans_ttf_arr,
        DEJAVU_SANS_LEN);
    g_state.font = TTF_OpenFontIO(stream, 1, (float)g_state.font_size);
  }

  if (!g_state.font) {
    fprintf(stderr, "[pickit err] Couldn't load font for SDL3 ttf: %s\n",
        SDL_GetError());
    return 0;
  }

  return 1;
}

/*
** Takes care of closing all the SDL related structures that are created during
** setup_sdl_context
** To be called once at the end of the program
*/
static void close_sdl_context(void)
{
  TTF_DestroyRendererTextEngine(g_state.text_eng);
  TTF_CloseFont(g_state.font);
  SDL_DestroyRenderer(g_state.renderer);
  SDL_DestroyWindow(g_state.window);
  TTF_Quit();
  SDL_Quit();
}

/*
** Loads the program input from stdin, this currently takes a formatted string
** where entries are newline delimited.
** TODO(andrea): check if we can do this in a non blocking way with SDL threads.
*/
static void get_input_from_stdin(void)
{
  size_t nb = fread(g_state.raw_input, 1, MAX_INPUT_BYTES, stdin);
  IDM_StringView input_view = { g_state.raw_input, nb };

  while (input_view.size > 0) {
    IDM_StringView to_add = idm_string_view_chop_left(&input_view, '\n');
    to_add = idm_string_view_trim(to_add);
    if (to_add.size == 0) { continue; }
    if (g_state.entries_count == MAX_INPUT_ENTRIES) { break; }
    g_state.entries[g_state.entries_count++] = to_add;
  }
  
  if (input_view.size > 0 && g_state.entries_count == MAX_INPUT_ENTRIES) {
    g_state.bar_color = (SDL_Color) { 255, 0, 0, SDL_ALPHA_OPAQUE };
  }
}

/*
** Takes the events generated by SDL and maps them to actions over the UI. The
** event types that we currently have to handle are simple keyboard clicks to
** move the selected box and modify the query
** TODO(andrea): add mouse support?
*/
static int handle_user_input(SDL_Event *event, int *chosen)
{
  IDM_ASSERT(chosen);
  IDM_ASSERT(event);

  if (event->type == SDL_EVENT_KEY_DOWN) {
    SDL_Keycode k = event->key.key;
    if (k == SDLK_ESCAPE) { return 0; }
    else if (k == SDLK_RETURN) { *chosen = 1; }
    else if (k == SDLK_DOWN) { 
      g_state.selected_entry += 1;
      g_state.selected_entry %= g_state.entries_count;
    } else if (k == SDLK_UP) {
      g_state.selected_entry -= 1;
      g_state.selected_entry = IDM_MIN(g_state.selected_entry,
          g_state.entries_count - 1);
    } else if (k == SDLK_BACKSPACE && g_state.query_length > 0) {
      size_t i = g_state.query_length - 1; 
      while (i > 0 && ((unsigned char)g_state.query[i] & 0xC0) == 0x80) { i--; }
      g_state.query[i] = '\0';
      g_state.query_length = i;
    } else if (k == SDLK_D) {
      if (SDL_GetModState() & (SDL_KMOD_LCTRL | SDL_KMOD_RCTRL)) {
        g_state.query_length = 0;
        g_state.query[0] = '\0';
      }
    }
  } else if (event->type == SDL_EVENT_TEXT_INPUT) {
    if (!g_state.disable_search_bar) {
      size_t n = strlen(event->text.text);
      if (g_state.query_length + n <= MAX_QUERY_LENGTH && n > 0) {
        char *p = g_state.query + g_state.query_length;
        memcpy(p, event->text.text, n);
        g_state.query_length += n;
        g_state.query[g_state.query_length] = '\0';
      }
    } else {
      /*
      ** TODO(andrea): think if there is something we can do even with the bar
      ** disabled that maybe enables some cool interaction
      */
    }
  }
  return 1;
}

/*
** Calculates a match score for each entry against the current query string.
** These scores are then going to be used for sorting the entries inside the
** view in order to have an effective search via text.
** TODO(andrea): check for the best fuzzy search algorithm that can also be typo
** relisient. 
*/

#define SCORE_EXACT_MATCH            (0)
#define SCORE_PREFIX_MATCH           (10000)
#define SCORE_PREFIX_MATCH_CI        (15000)
#define SCORE_SUBSTRING_MATCH        (20000)
#define SCORE_SUBSTRING_MATCH_CI     (25000)
#define SCORE_FUZZY_MATCH            (50000)

#define SIMILARITY_SWAP_COST         (1)
#define SIMILARITY_SUBSTITUTION_COST (2)
#define SIMILARITY_INSERTION_COST    (2)
#define SIMILARITY_DELETION_COST     (2)

#if SIMILARITY_INSERTION_COST != SIMILARITY_DELETION_COST
  #error insertion and deletion cost must be equal for distance function
#endif /* SIMILARITY_INSERTION_COST != SIMILARITY_DELETION_COST */

static void compute_similarity_scores(void)
{
  size_t row0[MAX_QUERY_LENGTH + 1];  
  size_t row1[MAX_QUERY_LENGTH + 1];  
  size_t row2[MAX_QUERY_LENGTH + 1];  
  IDM_ErrorCode err = IDM_ERROR_NONE;
  IDM_StringView qv = { g_state.query, g_state.query_length };

  for (size_t i = 0; i < g_state.entries_count; i++) {
    g_state.ordered_entries[i] = i;
  }

  if (qv.size == 0) { return; }

  for (size_t i = 0; i < g_state.entries_count; i++) {
    if (idm_string_view_equals(g_state.entries[i], qv)) {
      g_state.similarity_scores[i] = SCORE_EXACT_MATCH;
    } else if (idm_string_view_starts_with(g_state.entries[i], qv)) {
      g_state.similarity_scores[i] = SCORE_PREFIX_MATCH;
    } else if (idm_string_view_starts_with_ci(g_state.entries[i], qv)) {
      g_state.similarity_scores[i] = SCORE_PREFIX_MATCH_CI;
    } else if (idm_string_view_contains(g_state.entries[i], qv)) {
      g_state.similarity_scores[i] = SCORE_SUBSTRING_MATCH;
    } else if (idm_string_view_contains_ci(g_state.entries[i], qv)) {
      g_state.similarity_scores[i] = SCORE_SUBSTRING_MATCH_CI;
    } else {
      size_t tmp, full, pre, best;
      size_t minsize = IDM_MIN(qv.size, g_state.entries[i].size);
      IDM_StringView qvclamp = { qv.data, minsize };
      IDM_StringView enclamp = { g_state.entries[i].data, minsize };

      g_state.similarity_scores[i] = 0;

      err = idm_string_view_osa_score(g_state.entries[i], qv,
        SIMILARITY_INSERTION_COST, SIMILARITY_DELETION_COST,
        SIMILARITY_SUBSTITUTION_COST, SIMILARITY_SWAP_COST,
        row0, row1, row2, g_state.query_length + 1, &full); 
      IDM_ASSERT(err == IDM_ERROR_NONE);

      err = idm_string_view_osa_score(enclamp, qvclamp,
        SIMILARITY_INSERTION_COST, SIMILARITY_DELETION_COST,
        SIMILARITY_SUBSTITUTION_COST, SIMILARITY_SWAP_COST,
        row0, row1, row2, g_state.query_length + 1, &pre);
      IDM_ASSERT(err == IDM_ERROR_NONE);

      best = IDM_MIN(full, pre) + SCORE_FUZZY_MATCH;
      err = idm_size_checked_add(g_state.similarity_scores[i], best, &tmp);
      if (err != IDM_ERROR_NONE) { g_state.similarity_scores[i] = SIZE_MAX; }
      else { g_state.similarity_scores[i] = tmp; }
    }
  }

  for (size_t i = 1; i < g_state.entries_count; i++) {
    size_t key = g_state.ordered_entries[i];
    size_t j = i;

    while (j > 0 &&
        g_state.similarity_scores[g_state.ordered_entries[j - 1]] >
        g_state.similarity_scores[key]) {

      g_state.ordered_entries[j] = g_state.ordered_entries[j - 1];
      j--;
    }
    g_state.ordered_entries[j] = key;
  }
}

/*
** Takes care of rendering the entire user interface, showing the (optional) box
** with the query string and all the visible entries.
*/
static size_t get_fitting_prefix(const char *str, size_t len, int max_width,
    int ellipsis_width)
{
  size_t prefix = 0;

  while (prefix < len) {
    int width, height;
    size_t next = prefix + 1;
    while (next < len && ((unsigned char)str[next] & 0xC0) == 0x80) { next++; }
    IDM_ASSERT(TTF_GetStringSize(g_state.font, str, next, &width, &height));
    if (width + ellipsis_width > max_width) { break; }
    prefix = next;
  }

  return prefix;
}

static void render_user_window(void)
{
  float padding = g_state.padding;
  float row_step = g_state.row_height + g_state.row_gap;

  SET_C(g_state.bg_color);
  SDL_RenderClear(g_state.renderer);

  {
    SDL_FRect l = { 0, 0, 2, g_state.window_height };
    SDL_FRect r = { g_state.window_width - 2, 0, 2, g_state.window_height };
    SDL_FRect b = { 0, g_state.window_height - 2, g_state.window_width, 2 };
    SDL_FRect t = { 0, 0, g_state.window_width, 2 };

    SET_C(g_state.border_color);
    SDL_RenderFillRect(g_state.renderer, &b);
    SDL_RenderFillRect(g_state.renderer, &t);
    SDL_RenderFillRect(g_state.renderer, &l);
    SDL_RenderFillRect(g_state.renderer, &r);
  }

  TTF_Text *text = TTF_CreateText(g_state.text_eng, g_state.font, "", 0);
  IDM_ASSERT(text);

  if (!g_state.disable_search_bar) {
    SDL_FRect search_box = {
      padding,
      padding,
      g_state.window_width - 2.0f * padding,
      g_state.row_height + g_state.spacing
    };

    SET_C(g_state.box_color);
    SDL_RenderFillRect(g_state.renderer, &search_box);

    const char *query = idm_scratch_formatted_string("> %.*s",
        (int)g_state.query_length, g_state.query);

    IDM_ASSERT(TTF_SetTextString(text, query, strlen(query)));
    SET_TC(text, g_state.text_color);

    IDM_ASSERT(TTF_DrawRendererText(text, search_box.x + g_state.spacing,
          search_box.y +
          (search_box.h - g_state.font_size) / 2.0f));
  }

  float results_top = padding;
  if (!g_state.disable_search_bar) {
    results_top += g_state.row_height + g_state.spacing + g_state.row_gap;
  }

  float available_height = g_state.window_height - results_top - padding;

  size_t visible_rows = 1;
  if (available_height >= g_state.row_height) {
    visible_rows = (size_t)((available_height + g_state.row_gap) / row_step);
  }

  int scrollbar_needed = g_state.entries_count > visible_rows;
  visible_rows = IDM_MIN(visible_rows, g_state.entries_count);

  if (g_state.entries_count == 0) { TTF_DestroyText(text); return; }

  if (g_state.selected_entry < g_state.scroll_offset) {
    g_state.scroll_offset = g_state.selected_entry;
  } else if (g_state.selected_entry >=
      g_state.scroll_offset + visible_rows) {
    g_state.scroll_offset = g_state.selected_entry - visible_rows + 1;
  }

  size_t end = g_state.scroll_offset + visible_rows;
  if (end > g_state.entries_count) { end = g_state.entries_count; }

  int ellipsis_width, ellipsis_height;
  IDM_ASSERT(TTF_GetStringSize(g_state.font, "...", 3, &ellipsis_width,
        &ellipsis_height));

  for (size_t i = g_state.scroll_offset; i < end; i++) {
    IDM_StringView entry = g_state.entries[g_state.ordered_entries[i]];

    SDL_FRect box = {
      padding,
      results_top + (float)(i - g_state.scroll_offset) * row_step,
      g_state.window_width - 2.0f * padding,
      g_state.row_height
    };

    if (scrollbar_needed) { box.w -= 10.f; }

    if (i == g_state.selected_entry) { SET_C(g_state.sel_box_color); }
    else { SET_C(g_state.box_color); }
    SDL_RenderFillRect(g_state.renderer, &box);

    int text_width, text_height;
    IDM_ASSERT(TTF_GetStringSize(g_state.font, entry.data, entry.size,
          &text_width, &text_height));

    int max_text_width = (int)(box.w - 2.0f * g_state.spacing);
    const char *display = entry.data;
    size_t display_len = entry.size;
    char truncated[MAX_INPUT_BYTES + sizeof("...")];

    if (text_width > max_text_width) {
      size_t prefix = get_fitting_prefix(entry.data, entry.size, max_text_width,
          ellipsis_width);

      memcpy(truncated, entry.data, prefix);
      display_len = prefix;

      if (max_text_width >= ellipsis_width) {
        memcpy(truncated + display_len, "...", 3);
        display_len += 3;
      }

      truncated[display_len] = '\0';
      display = truncated;
    }

    IDM_ASSERT(TTF_SetTextString(text, display, display_len));
    SET_TC(text, g_state.text_color);

    IDM_ASSERT(TTF_DrawRendererText(text, box.x + g_state.spacing,
        box.y + (box.h - g_state.font_size) / 2.0f));
  }

  if (g_state.entries_count > visible_rows) {
    float bar_width = 4.0f;
    float bar_x = g_state.window_width - padding - bar_width;
    float bar_y = results_top;
    float bar_height = g_state.window_height - results_top - padding;

    SDL_FRect track = { bar_x, bar_y, bar_width, bar_height };

    SET_C(g_state.box_color);
    SDL_RenderFillRect(g_state.renderer, &track);

    float thumb_height = bar_height *
      ((float)visible_rows / (float)g_state.entries_count);

    thumb_height = IDM_CLAMP(thumb_height, 12.0, bar_height);
    size_t max_scroll = g_state.entries_count - visible_rows;
    float progress = max_scroll > 0
      ? (float)g_state.scroll_offset / (float)max_scroll
      : 0.0f;

    float thumb_y = bar_y + progress * (bar_height - thumb_height);
    SDL_FRect thumb = { bar_x, thumb_y, bar_width, thumb_height };
    SET_C(g_state.bar_color);
    SDL_RenderFillRect(g_state.renderer, &thumb);
  }

  TTF_DestroyText(text);
}

/*
** Entry point for the program, simply takes care of wiring all the functions
** above together along with the flag parsing.
** Overall, the tool is suppose to return 0 and the choice on success and 1 on
** failure.
** Any script that calls this tool is then supposed to take a specific action
** depending on the user choice.
*/
int main(int argc, const char **argv)
{
  int chosen = 0;
  IDM_ErrorCode error = IDM_ERROR_NONE;
  IDM_ArgsParser argp = IDM_ARGS_PARSER_INIT(argc, argv);

  set_default_g_state_values();

  while ((error = idm_args_parser_get_next(&argp, ARGSSTR)) == IDM_ERROR_NONE &&
      argp.option != '\0') {

    switch (argp.option) {
      case 'f': g_state.font_path = argp.optarg; break;
      case 'd': g_state.disable_decorations = 1; break;
      case 'b': g_state.disable_search_bar  = 1; break;
      case 'h': fputs(HELPSTR, stdout); return 0;
      case 's':
        if ((error = parse_font_size_arg(argp.optarg)) != IDM_ERROR_NONE) {
          fprintf(stderr, "[pickit err] bad font size str %s\n", argp.optarg);
          return 1;
        }
        break;
      case 'w':
        if ((error = parse_window_size_arg(argp.optarg)) != IDM_ERROR_NONE) {
          fprintf(stderr, "[pickit err] bad window size str %s\n", argp.optarg);
          return 1;
        }
        break;
    } 

  }

  if (error != IDM_ERROR_NONE) {
    fprintf(stderr, "[pickit err] invalid flag %c\n", argp.option);
    return 1;
  }

  compute_ui_layout();
  if (!setup_sdl_context()) { return 1; }

  get_input_from_stdin();
  if (g_state.entries_count == 0) { goto prog_end; }

  /*
  ** These seem to be needed on systems that use tiling window managers to get
  ** them to focus the window right away so that the user can interact with it
  ** without having to click with the mouse.
  ** Tested only on macOS with aerospace so far.
  ** I do not expect this to cause problems on other systems
  */
  SDL_ShowWindow(g_state.window);
  SDL_RaiseWindow(g_state.window);

  if (!g_state.disable_search_bar) { SDL_StartTextInput(g_state.window); }
  while (!chosen) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      size_t old_len = g_state.query_length;
      if (event.type == SDL_EVENT_QUIT) { goto prog_end; }
      if (!handle_user_input(&event, &chosen)) { goto prog_end; }
      if (old_len != g_state.query_length && !g_state.disable_search_bar) {
        g_state.selected_entry = 0;
        g_state.scroll_offset  = 0;
        compute_similarity_scores();
      }
    }
    render_user_window();
    SDL_RenderPresent(g_state.renderer);
  }
  if (!g_state.disable_search_bar) { SDL_StopTextInput(g_state.window); }

  if (chosen) {
    size_t x = g_state.selected_entry;
    IDM_StringView choice = g_state.entries[g_state.ordered_entries[x]];
    fprintf(stdout, "%.*s\n", (int)choice.size, choice.data);
  }

prog_end:
  close_sdl_context();
  return chosen ? 0 : 1;
}
