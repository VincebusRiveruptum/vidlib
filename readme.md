## VGA-VESA Simple DOS Driver library 

Vincebus Riveruptum - 2026
 
Free to use. Currently on a experimental stage.
The author is not responsible for any damages caused by misuse of this program.

---

VIDLIB is a simple one file (well almost) centralized graphics library and driver for 
32-bit DOS projects. Written in ANSI C for 32-bit DOS environments. Compiled using 
Open Watcom v1.9

It supports:

- Text modes:
    - 80x25, 80x43, 80x50, 80x60
    - VESA text modes: 132x25, 132x43, 132x50, 132x60
- Graphic modes:
    - Mode 13h
    - Mode X
- Simple drawing functions (putCursor, putPixel, fastFill)
- Page flipping
- VBE functions
- Standalone main() testing

Currently at a experimental stage, originally just a plain library inside DCODE and BMPIO 
projects, but i decided to have it's own repo for better maintanibility.

---

### Compilation

```
    wcl386 vidlib.c dosmem.c -dSTANDALONE -bcl=dos4g
```

This will compile vidlib.exe, the executable is for testing purposes, allowing the user
for cycling all video modes supported pressing any key, it also checking VBE compliancy
and compatibility at the beginning.

No makefile yet but soon.