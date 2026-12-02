/*
** Author: AndreaTgc
** Description: a simple base layer for writing C programs in a safer and easier
** way. the goal is to build a layer of abstraction over the C standard library
** that makes stumbling into the classic C errors more difficult.
*/
#ifndef IDIOM_H
#define IDIOM_H

#include <stddef.h>

#ifndef IDMDEF
  #define IDMDEF extern
#endif /* IDMDEF */

#define IDM_ASSERT_FAIL_HERE(x) idm_assert_failure(x, __FILE__, __LINE__)

IDMDEF void idm_assert_failure(const char *cond, const char *file, size_t line);

#ifdef IDM_DEBUG_BUILD
  #define IDM_ASSERT(x) ((x) ? ((void)0) : IDM_ASSERT_FAIL_HERE("ASSERT("#x")"))
#else
  #define IDM_ASSERT(x) ((void)(0))
#endif

#ifdef IDM_COVERAGE_BUILD
  #define IDM_ALWAYS(x) (((void)(x)), 1)
  #define IDM_NEVER(x)  (((void)(x)), 0)
#else
  #define IDM_ALWAYS(x) ((x) ? 1 : (IDM_ASSERT_FAIL_HERE("ALWAYS("#x")"), 0))
  #define IDM_NEVER(x)  ((x) ? (IDM_ASSERT_FAIL_HERE("NEVER("#x")"), 1) : 0)
#endif

#define IDM_UNUSED(x) ((void)(x))
#define IDM_STATIC_ASSERT(x, m) typedef int idm_static_assert_##m[(x) ? 1 : -1]
#define IDM_STRINGIFY_(x) #x
#define IDM_STRINGIFY(x) IDM_STRINGIFY_(x)
#define IDM_GLUE_(a, b) a##b
#define IDM_GLUE(a, b) IDM_GLUE_(a, b)
#define IDM_ARRLEN(a) (sizeof(a) / sizeof(a[0]))
#define IDM_MAX(a, b) ((a) > (b) ? (a) : (b))
#define IDM_MIN(a, b) ((a) < (b) ? (a) : (b))
#define IDM_CLAMP(a, b, t) IDM_MAX(b, IDM_MIN(b, t))

#if defined(__GNUC__) || defined(__clang__)
  #define IDM_PRINTF_LIKE_FUNC(fmt, a) __attribute__((format(printf, fmt, a)))
#else
  #define IDM_PRINTF_LIKE_FUNC(fmt, a)
#endif

typedef enum {
  IDM_ERROR_NONE          = 0,
  IDM_ERROR_OOM           = 1,
  IDM_ERROR_OVERFLOW      = 2,
  IDM_ERROR_UNDERFLOW     = 3,
  IDM_ERROR_DIV_BY_ZERO   = 4,
  IDM_ERROR_PARSING       = 5,
  IDM_ERROR_INVALID_PARAM = 6,
} IDM_ErrorCode;

/*
** This section contains a bunch of safe arithmetic operations that guard from
** overflows and underflows.
** These operations return IDM_ERROR_NONE on success and IDM_ERROR_OVERFLOW or
** IDM_ERROR_UNDERFLOW depending on the operation's failure.
** Additionally, they may return IDM_ERROR_INVALID_PARAM in release builds where
** the IDM_ASSERT is disabled
*/

IDMDEF IDM_ErrorCode idm_size_checked_add(size_t a, size_t b, size_t *result);
IDMDEF IDM_ErrorCode idm_size_checked_sub(size_t a, size_t b, size_t *result);
IDMDEF IDM_ErrorCode idm_size_checked_mul(size_t a, size_t b, size_t *result);

IDMDEF IDM_ErrorCode idm_int_checked_add(int a, int b, int *result);
IDMDEF IDM_ErrorCode idm_int_checked_sub(int a, int b, int *result);
IDMDEF IDM_ErrorCode idm_int_checked_mul(int a, int b, int *result);

/*
** This implementation uses a scratch space for formatting strings that have are
** meant to be used in temporary allocations.
** The same scratch space is reused for every call, so storing the result of the
** first call and performing a second call invalidates the first result.
**
** The buffer size for the scratch space can be decided at compile time to fit
** your use case.
** If the formatted string would overflow the buffer size, it gets truncated and
** the function returns the truncated version
*/
#ifndef IDM_SCRATCH_FORMATTED_STR_BUFSIZE
  #define IDM_SCRATCH_FORMATTED_STR_BUFSIZE 512
#endif /* IDM_SCRATCH_FORMATTED_STR_BUFSIZE */

IDMDEF const char *idm_scratch_formatted_string(const char *fmt, ...)
  IDM_PRINTF_LIKE_FUNC(1, 2);

/*
** This string view implementation is for workflows where we do not need to have
** multiple copies of a string but instead just manipulate raw views into one
** that has already been allocated.
*/

typedef struct IDM_StringView IDM_StringView;
struct IDM_StringView {
  const char *data;
  size_t size;
};

IDMDEF IDM_StringView idm_string_view_from_parts(const char *data, size_t size);
IDMDEF IDM_StringView idm_string_view_from_cstr(const char *data);
IDMDEF IDM_StringView idm_string_view_trim(IDM_StringView sv);
IDMDEF IDM_StringView idm_string_view_trim_left(IDM_StringView sv);
IDMDEF IDM_StringView idm_string_view_trim_right(IDM_StringView sv);
IDMDEF IDM_StringView idm_string_view_chop_left(IDM_StringView *sv, char c);
IDMDEF IDM_StringView idm_string_view_chop_right(IDM_StringView *sv, char c);

IDMDEF IDM_ErrorCode idm_string_view_to_int(IDM_StringView sv, int *result);
IDMDEF IDM_ErrorCode idm_string_view_to_float(IDM_StringView sv, float *result); 

IDMDEF int idm_string_view_equals(IDM_StringView a, IDM_StringView b);
IDMDEF int idm_string_view_starts_with(IDM_StringView a, IDM_StringView b);
IDMDEF int idm_string_view_starts_with_ci(IDM_StringView a, IDM_StringView b);
IDMDEF int idm_string_view_ends_with(IDM_StringView a, IDM_StringView b);
IDMDEF int idm_string_view_ends_with_ci(IDM_StringView a, IDM_StringView b);
IDMDEF int idm_string_view_contains(IDM_StringView a, IDM_StringView b);
IDMDEF int idm_string_view_contains_ci(IDM_StringView a, IDM_StringView b);

/*
** Optimal string alignment score, this function takes two string views and
** computes a distance metrics for them. the lower the value the closer they are
** in contents.
** The costs should be tailored to the heuristics you value for your project and
** the row0, row1, and row2 buffers should be of size of at least the length of
** the second substring + 1 (pass their size (number of elements size_t, not
** bytes) in the capacity parameter so that the function can check it.
** Moreover, row0, row1 and row2 must NOT overlap otherwise the function will
** return a wrong value.
** In case of return value IDM_ERROR_NONE, the result is stored in *result;
*/
IDMDEF IDM_ErrorCode idm_string_view_osa_score(IDM_StringView first,
    IDM_StringView second, size_t ins_cost, size_t del_cost, size_t sub_cost,
    size_t swap_cost, size_t *row0, size_t *row1, size_t *row2, size_t capacity,
    size_t *result); 

/*
** This section contains some char related utilities that are supposed to be an
** alternative to some functions in ctype.h.
** I prefer to use these because i have one less included header and then i can
** totally control how they behave on incorrect inputs
*/

IDMDEF int idm_char_is_space(char c);
IDMDEF int idm_char_is_digit(char c);
IDMDEF int idm_char_to_digit(char c);
IDMDEF char idm_char_to_lower(char c);
IDMDEF char idm_char_to_upper(char c);

/*
** getopt style flag argp. This can be used for parsing short form executable
** arguments. It doesn't support all the functionalities of getopt for now but
** it does the job for what i care about.
**
** The user has to provide a spec string when calling the get_next function and
** that string has to comply to a couple formatting rules:
** - Each character in the string is treated as a possible flag for the program
** - If a character is followed by the ':' character, that flag is expected to
**   be followed by a value. A missing value is reported as an error
** - Not all characters can be executable flags, as of now only uppercase and
**   lowercase letters are supported. Using any other char might lead to errors
**   or behaviour that comes from the lack of implementation for that specific
**   character.
*/

typedef struct IDM_ArgsParser IDM_ArgsParser;
struct IDM_ArgsParser {
  int current;
  int offset;
  char option;
  const char *optarg;
  int argc;
  const char **argv;
};

#define IDM_ARGS_PARSER_INIT(argc, argv) { 1, 1, '\0', NULL, argc, argv }

IDMDEF IDM_ErrorCode idm_args_parser_get_next(IDM_ArgsParser *argp,
    const char *spec);

#endif /* IDIOM_H */

#ifdef IDIOM_IMPLEMENTATION
#ifndef IDIOM_IMPLEMENTATION_ALREADY_INCLUDED
#define IDIOM_IMPLEMENTATION_ALREADY_INCLUDED

#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdarg.h>

IDMDEF void idm_assert_failure(const char *cond, const char *file, size_t line)
{
  fprintf(stderr, "[IDM_ASSERT] %s:%zu -- %s\n", file, line, cond);
  abort();
}

IDMDEF IDM_ErrorCode idm_size_checked_add(size_t a, size_t b, size_t *result)
{
  IDM_ASSERT(result);
  if (!result) { return IDM_ERROR_INVALID_PARAM; }
  if (a > SIZE_MAX - b) { return IDM_ERROR_OVERFLOW; }
  *result = a + b;
  return IDM_ERROR_NONE;
}

IDMDEF IDM_ErrorCode idm_size_checked_sub(size_t a, size_t b, size_t *result)
{
  IDM_ASSERT(result);
  if (!result) { return IDM_ERROR_INVALID_PARAM; }
  if (b > a) { return IDM_ERROR_UNDERFLOW; }
  *result = a - b;
  return IDM_ERROR_NONE;
}

IDMDEF IDM_ErrorCode idm_size_checked_mul(size_t a, size_t b, size_t *result)
{
  IDM_ASSERT(result);
  if (!result) { return IDM_ERROR_INVALID_PARAM; }
  if (b == 0) { *result = 0; return IDM_ERROR_NONE; }
  if (a > SIZE_MAX / b) { return IDM_ERROR_OVERFLOW; }
  *result = a * b;
  return IDM_ERROR_NONE;
}

IDMDEF IDM_ErrorCode idm_int_checked_add(int a, int b, int *result)
{
  IDM_ASSERT(result);
  if (!result) { return IDM_ERROR_INVALID_PARAM; }
  if (b > 0 && a > INT_MAX - b) { return IDM_ERROR_OVERFLOW;  }
  if (b < 0 && a < INT_MIN - b) { return IDM_ERROR_UNDERFLOW; }
  *result = a + b;
  return IDM_ERROR_NONE;
}

IDMDEF IDM_ErrorCode idm_int_checked_sub(int a, int b, int *result)
{
  IDM_ASSERT(result);
  if (!result) { return IDM_ERROR_INVALID_PARAM; }
  if (b < 0 && a > INT_MAX + b) { return IDM_ERROR_OVERFLOW;  }
  if (b > 0 && a < INT_MIN + b) { return IDM_ERROR_UNDERFLOW; }
  *result = a - b;
  return IDM_ERROR_NONE;
}

IDMDEF IDM_ErrorCode idm_int_checked_mul(int a, int b, int *result)
{
  IDM_ASSERT(result);
  if (!result) return IDM_ERROR_INVALID_PARAM;
  if (a == 0 || b == 0) { *result = 0; return IDM_ERROR_NONE; }
  if (a > 0) {
    if (b > 0) {
      if (a > INT_MAX / b) { return IDM_ERROR_OVERFLOW; }
    } else {
      if (b < INT_MIN / a) { return IDM_ERROR_UNDERFLOW; }
    }
  } else {
    if (b > 0) {
      if (a < INT_MIN / b) { return IDM_ERROR_UNDERFLOW; }
    } else {
      if (a < INT_MAX / b) { return IDM_ERROR_OVERFLOW; }
    }
  }
  *result = a * b;
  return IDM_ERROR_NONE;
}

IDMDEF const char *idm_scratch_formatted_string(const char *fmt, ...)
{
  static char buf[IDM_SCRATCH_FORMATTED_STR_BUFSIZE] = { 0 };
  va_list va;
  va_start(va, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, va);
  va_end(va);
  if (n < 0) { buf[0] = '\0'; return NULL; }
  return &buf[0];
}

IDMDEF IDM_StringView idm_string_view_from_parts(const char *data, size_t size)
{
  IDM_StringView s;
  s.data = data;
  s.size = size;
  return s;
}

IDMDEF IDM_StringView idm_string_view_from_cstr(const char *data)
{
  if (!data) { return idm_string_view_from_parts("", 0); }
  return idm_string_view_from_parts(data, strlen(data));
}

IDMDEF IDM_StringView idm_string_view_trim(IDM_StringView sv)
{
  sv = idm_string_view_trim_left(sv);
  sv = idm_string_view_trim_right(sv);
  return sv;
}

IDMDEF IDM_StringView idm_string_view_trim_left(IDM_StringView sv)
{
  while (sv.size > 0 && idm_char_is_space(sv.data[0])) {
    sv.data += 1;
    sv.size -= 1;
  }
  return sv;
}

IDMDEF IDM_StringView idm_string_view_trim_right(IDM_StringView sv)
{
  while (sv.size > 0 && idm_char_is_space(sv.data[sv.size - 1])) {
    sv.size -= 1;
  }
  return sv;
}

IDMDEF IDM_StringView idm_string_view_chop_left(IDM_StringView *sv, char c)
{
  IDM_ASSERT(sv);
  IDM_StringView res = *sv;
  size_t i = 0;
  while (i < sv->size && sv->data[i] != c) { i++; }
  res.size = i;
  size_t consume = (i < sv->size) ? i + 1 : i;
  sv->data += consume;
  sv->size -= consume;
  return res;
}

IDMDEF IDM_StringView idm_string_view_chop_right(IDM_StringView *sv, char c)
{
  IDM_ASSERT(sv);
  size_t i = sv->size;
  while (i > 0 && sv->data[i - 1] != c) { i--; }
  IDM_StringView res = idm_string_view_from_parts(sv->data + i, sv->size - i);
  sv->size = (i > 0) ? i - 1 : 0;
  return res;
}

IDMDEF IDM_ErrorCode idm_string_view_to_int(IDM_StringView sv, int *result)
{
  IDM_ErrorCode err = IDM_ERROR_NONE;
  int negative = 0;
  int accumulator = 0;
  size_t index = 0;

  if (sv.size == 0) { return IDM_ERROR_PARSING; }
  if (sv.data[0] == '-') { negative = 1; index = 1; } 
  else if (sv.data[0] == '+') { index = 1; }
  if (index == sv.size) { return IDM_ERROR_PARSING; }
  for (; index < sv.size; index++) {
    if (!idm_char_is_digit(sv.data[index])) { return IDM_ERROR_PARSING; }
    err = idm_int_checked_mul(accumulator, 10, &accumulator);
    if (err != IDM_ERROR_NONE) { return err; }
    int to_add = sv.data[index] - '0';
    if (negative) {
      err = idm_int_checked_sub(accumulator, to_add, &accumulator);
    } else {
      err = idm_int_checked_add(accumulator, to_add, &accumulator);
    }
    if (err != IDM_ERROR_NONE) { return err; } 
  }

  *result = accumulator;
  return IDM_ERROR_NONE;
}

IDMDEF IDM_ErrorCode idm_string_view_to_float(IDM_StringView sv, float *result)
{
  return IDM_ERROR_NONE;
}

IDMDEF int idm_string_view_equals(IDM_StringView a, IDM_StringView b)
{
  return a.size == b.size && memcmp(a.data, b.data, a.size) == 0;
}

IDMDEF int idm_string_view_starts_with(IDM_StringView a, IDM_StringView b)
{
  return a.size >= b.size && memcmp(a.data, b.data, b.size) == 0;
}

IDMDEF int idm_string_view_starts_with_ci(IDM_StringView a, IDM_StringView b)
{
  if (b.size > a.size) { return 0; }
  for (size_t i = 0; i < b.size; i++) {
    if (idm_char_to_lower(a.data[i]) != idm_char_to_lower(b.data[i])) {
      return 0;
    }
  }
  return 1;
}

IDMDEF int idm_string_view_ends_with(IDM_StringView a, IDM_StringView b)
{
  return a.size >= b.size &&
         memcmp(a.data + a.size - b.size, b.data, b.size) == 0;
}

IDMDEF int idm_string_view_ends_with_ci(IDM_StringView a, IDM_StringView b)
{
  if (b.size > a.size) { return 0; }
  for (size_t i = 0; i < b.size; i++) {
    char ca = a.data[a.size - b.size + i];
    if (idm_char_to_lower(ca) != idm_char_to_lower(b.data[i])) {
      return 0;
    }
  }
  return 1;
}

IDMDEF int idm_string_view_contains(IDM_StringView a, IDM_StringView b)
{
  if (b.size > a.size) { return 0; }
  for (size_t i = 0; i <= a.size - b.size; i++) {
    if (memcmp(a.data + i, b.data, b.size) == 0) { return 1; } 
  }
  return 0;
}

IDMDEF int idm_string_view_contains_ci(IDM_StringView a, IDM_StringView b)
{
  if (b.size > a.size) { return 0; }
  for (size_t i = 0; i <= a.size - b.size; i++) {
    if (idm_char_to_lower(a.data[i]) == idm_char_to_lower(b.data[0])) {
      size_t count = 0;
      for (; count < b.size; count++) {
        char la = idm_char_to_lower(a.data[i + count]);
        char lb = idm_char_to_lower(b.data[count]);
        if (la != lb) { break; }
      }
      if (count == b.size) { return 1; }
    }
  }
  return 0;
}

IDMDEF IDM_ErrorCode idm_string_view_osa_score(IDM_StringView first,
    IDM_StringView second, size_t ins_cost, size_t del_cost, size_t sub_cost,
    size_t swap_cost, size_t *row0, size_t *row1, size_t *row2, size_t capacity,
    size_t *result) 
{
  size_t tmp;
  size_t required_capacity;
  IDM_ErrorCode err_code = IDM_ERROR_NONE;

  if (!row0 || !row1 || !row2 || !result) { return IDM_ERROR_INVALID_PARAM; }
  if ((!first.data && first.size > 0) || (!second.data && second.size > 0)) {
    return IDM_ERROR_INVALID_PARAM;
  }

  err_code = idm_size_checked_add(second.size, 1, &required_capacity);
  if (err_code != IDM_ERROR_NONE || capacity < required_capacity) {
    return IDM_ERROR_INVALID_PARAM;
  }

  for (size_t j = 0; j <= second.size; j++) {
    err_code = idm_size_checked_mul(j, ins_cost, &row1[j]);
    if (err_code != IDM_ERROR_NONE) { return err_code; }
  }

  for (size_t i = 0; i < first.size; i++) {
    err_code = idm_size_checked_add(i, 1, &tmp);
    if (err_code != IDM_ERROR_NONE) { return err_code; }

    err_code = idm_size_checked_mul(tmp, del_cost, &row2[0]);
    if (err_code != IDM_ERROR_NONE) { return err_code; }

    for (size_t j = 0; j < second.size; j++) {

      size_t cost = first.data[i] == second.data[j] ? 0 : sub_cost;
      err_code = idm_size_checked_add(row1[j], cost, &row2[j + 1]);
      if (err_code != IDM_ERROR_NONE) { return err_code; }

      if (i > 0 && j > 0 && first.data[i - 1] == second.data[j] &&
          first.data[i] == second.data[j - 1]) {

        err_code = idm_size_checked_add(row0[j - 1], swap_cost, &tmp);
        if (err_code == IDM_ERROR_NONE && tmp < row2[j + 1]) {
          row2[j + 1] = tmp;
        } else if (err_code != IDM_ERROR_NONE) {
          return err_code;
        }

      }

      err_code = idm_size_checked_add(row1[j + 1], del_cost, &tmp);
      if (err_code == IDM_ERROR_NONE && tmp < row2[j + 1]) {
        row2[j + 1] = tmp;
      } else if (err_code != IDM_ERROR_NONE) {
        return err_code;
      }

      err_code = idm_size_checked_add(row2[j], ins_cost, &tmp);
      if (err_code == IDM_ERROR_NONE && tmp < row2[j + 1]) {
        row2[j + 1] = tmp;
      } else if (err_code != IDM_ERROR_NONE) {
        return err_code;
      }

    }

    size_t *swap = row0;
    row0 = row1;
    row1 = row2;
    row2 = swap;
  }

  *result = row1[second.size];
  return IDM_ERROR_NONE;
}

IDMDEF int idm_char_is_space(char c)
{
  return c == ' '  || c == '\n' || c == '\r'
     ||  c == '\t' || c == '\v' || c == '\f';
}

IDMDEF int idm_char_is_digit(char c)
{
  return c >= '0' && c <= '9';
}

IDMDEF int idm_char_to_digit(char c)
{
  IDM_ASSERT(idm_char_is_digit(c));
  return c - '0';
}

IDMDEF char idm_char_to_lower(char c)
{
  if (c >= 'A' && c <= 'Z') { return c - ('A' - 'a'); }
  return c;
}

IDMDEF char idm_char_to_upper(char c)
{
  if (c >= 'a' && c <= 'z') { return c + ('A' - 'a'); }
  return c;
}

IDMDEF IDM_ErrorCode idm_args_parser_get_next(IDM_ArgsParser *argp,
    const char *spec)
{
  IDM_ASSERT(argp);
  IDM_ASSERT(spec);
  if (!argp|| !spec) { return IDM_ERROR_INVALID_PARAM; }
  argp->option = '\0';
  argp->optarg = NULL;
  // For now, we reject this type of optstring because I do not want to add the
  // extra getopt behaviour that some implementations have
  if (spec[0] == ':') { return IDM_ERROR_INVALID_PARAM; }
  if (argp->current >= argp->argc) { return IDM_ERROR_NONE; }
  const char *arg = argp->argv[argp->current];
  if (!arg || arg[0] != '-' || arg[1] == '\0') { return IDM_ERROR_NONE; }
  if (argp->offset == 1 && strcmp(arg, "--") == 0) {
    argp->current++;
    return IDM_ERROR_NONE;
  }
  char option = arg[argp->offset++];
  const char *found = strchr(spec, option);
  argp->option = option;
  if (!found || option == ':') { return IDM_ERROR_PARSING; }
  if (found[1] == ':') {
    if (arg[argp->offset] != '\0') {
      argp->optarg   = &arg[argp->offset];
      argp->current += 1;
      argp->offset   = 1;
    } else if (argp->current + 1 < argp->argc) {
      argp->optarg   = argp->argv[argp->current + 1];
      argp->current += 2;
      argp->offset   = 1;
    } else {
      argp->option = '\0';
      return IDM_ERROR_PARSING;
    }
  } else if (arg[argp->offset] == '\0') {
    argp->current += 1;
    argp->offset   = 1;
  }
  return IDM_ERROR_NONE;
}

#endif /* IDIOM_IMPLEMENTATION_ALREADY_INCLUDED */
#endif /* IDIOM_IMPLEMENTATION */
