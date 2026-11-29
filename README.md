# pickit - a fast lightweight picker

Pickit is a small recreational project I started because I found myself wanting
a dmenu style utility on systems that do not run linux and I decided to write my
own instead of downloading one.
The project is still very much a work in progress (especially on the UI side),
I will keep updating it during the free time I have from my job and studies.

## Dependencies

This project relies on the following libraries:

- Standard C library
- SDL3
- SDL3_ttf

## Default font

The project ships an unmodified version of DejavuSans that is used to generate
an array of bytes that gets included in the main file and loaded as a default
font.
The user can specify their own font via the -f command line flags

## Building the project

Other than the dependencies listed above, you'll need a C compiler that supports
at least C99 and the xxd command line tool to build the embedded font array.
