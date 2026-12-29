#ifndef VIDLIB_H
#define VIDLIB_H

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <dos.h>

#ifdef STANDALONE
#include <conio.h>
#include <time.h>
#include <math.h>
#endif

#include "dosmem.h"

#if defined (bool) && (__cplusplus)
#else
typedef enum bool { false, true } bool ;
#endif

#define PAGE_SIZE 16000
#define NUM_PAGES 3
#define VID_WIDTH 320
#define VID_HEIGHT 200

#define _VIDREGS_LEN 10

typedef enum VideoMode {
    /* VGA modes */
    MODE_80X25,
    MODE_80X43,
    MODE_80X50,

    /* Vesa text modes*/
    MODE_80X60,
    MODE_132X25,
    MODE_132X43,
    MODE_132X50,
    MODE_132X60,

    /* VGA graph modes*/
    MODE_13h,
    MODE_X,
} VideoMode;

extern char *mode_dict[_VIDREGS_LEN];

typedef struct {
    int eax_scanlines;
    int ebx_vertres;        /* Also VBE Mode number */
    int eax_fontsize;
    int cols;
    int rows;
} _vidTextRegs;

/* VESA */
#pragma pack(push, 1)
typedef struct {
	char signature[4];	    /* must be "VESA" to indicate valid VBE support */
	uint16_t version;		/* VBE version; high byte is major version, low byte is minor version */
	uint32_t oem;			/* segment:offset pointer to OEM */
	uint32_t capabilities;  /* bitfield that describes card capabilities */
	uint32_t video_modes;	/* segment:offset pointer to list of supported video modes */
	uint16_t video_memory;	/* amount of video memory in 64KB blocks */
	uint16_t software_rev;	/* software revision */
	uint32_t vendor;		/* segment:offset to card vendor string */
	uint32_t product_name;	/* segment:offset to card model name */
	uint32_t product_rev;	/* segment:offset pointer to product revision */
	char reserved[222];		/* reserved for future expansion */
	char oem_data[256];		/* OEM BIOSes store their strings in this area */
} VbeInfoStructure;         /* 512 bytes, fixed VBE layout */
#pragma pack(pop)

/*
     Used by INT 10h 0x4F01 to obtain information about specified
    video modes when VESA support is present.
*/
#pragma pack(push, 1)
typedef struct {
    uint16_t rModeAttrs;
    unsigned char rWinAAttrs;
    unsigned char rWinBAttrs;
    uint16_t wWinGran;
    uint16_t wWinSize;
    uint16_t wWinASeg;
    uint16_t wWinBSeg;
    uint32_t pfWinFnPtr;
    uint16_t wScanLineSiz;
    uint16_t wHorizRes;
    uint16_t wVertRes;
    unsigned char bCharWide;
    unsigned char bCharHigh;
    unsigned char bPlaneCnt;
    unsigned char bBitsPerPel;
    unsigned char bBankCnt;
    unsigned char bMemModel;
    unsigned char bBankSize;
} VbeModeInfo;
#pragma pack(pop)

/* CONSTANTS ===========================================================================*/
/* VGA Regs */
#define ATTR_ADDR 0x3c0
#define MISC_ADDR 0x3c2
#define VGAENABLE_ADDR 0x3c3
#define SEQU_ADDR 0x3c4
#define GRAC_ADDR 0x3ce
#define CRTC_ADDR 0x3d4
#define STATUS_ADDR 0x3da
#define CHIPSTECH_ADDR 0x3d6
#define VIDEO_BUFFER_ADDR 0xB8000

/* GLOBALS ================================================================= */

extern VbeInfoStructure *vbe_info;
extern VbeModeInfo *vbe_mode_info;

extern unsigned short *textmemptr;
extern unsigned char *graphmemptr;
extern unsigned char graph_aux_buffer[64000];

extern unsigned char video_cols;
extern unsigned char video_rows;
extern unsigned char current_cursor_x;
extern unsigned char current_cursor_y;

extern unsigned char current_mode;

extern bool enable_page_flipping;
extern unsigned char current_page;
extern unsigned char next_page;
extern unsigned long page_offsets[NUM_PAGES];

extern void (*fptrPutPixel)(unsigned int,unsigned int, unsigned char);
extern unsigned char (*fptrGetPixel)(unsigned int,unsigned int);
extern void (*fptrFlipPage)(void);
extern void (*fptrDrawRect)(
    unsigned int,
    unsigned int,
    unsigned int,
    unsigned int,
    unsigned char
);
extern void (*fptrFillRect)(
    unsigned int,
    unsigned int,
    unsigned int,
    unsigned int,
    unsigned char
);
extern void (*fptrClearScreen)(unsigned char);
/* PROTOYPES ===========================================================================*/

void setPage(unsigned char page);
void setGraphFunctionPtr(VideoMode mode);

void putPixelModeX(unsigned int x, unsigned int y, unsigned char color);
unsigned char getPixelModeX(unsigned int x, unsigned int y);
void flipPageModeX();
void clearScreenModeX(unsigned char color);
void drawRectModeX(
    unsigned int x1,
    unsigned int x2,
    unsigned int y1,
    unsigned int y2,
    unsigned char color
);
void fillRectModeX(
    unsigned int x1,
    unsigned int x2,
    unsigned int y1,
    unsigned int y2,
    unsigned char color
);

void putPixelMode13(unsigned int x, unsigned int y, unsigned char color);
unsigned char getPixelMode13(unsigned int x, unsigned int y);
void flipPageMode13();
void clearScreenMode13(unsigned char color);
void drawRectMode13(
    unsigned int x1,
    unsigned int x2,
    unsigned int y1,
    unsigned int y2,
    unsigned char color
);
void fillRectMode13(
    unsigned int x1,
    unsigned int x2,
    unsigned int y1,
    unsigned int y2,
    unsigned char color
);

/* Top layer functions =================================================*/

int checkVBEMode(VideoMode mode);
int getVBEInfo(void);
int setVideoMode(VideoMode videomode, bool clear);
void setPal(
    unsigned char color,
    unsigned char r,
    unsigned char g,
    unsigned char b
);

void clearBuffer(unsigned short *buffer);
void putCursor(unsigned char x, unsigned char y);
void putPixel(unsigned int x, unsigned int y, unsigned char color);
unsigned char getPixel(unsigned int x, unsigned int y);
void flipPage(void);
void clearScreen(unsigned char color);
void drawRect(
    unsigned int x1,
    unsigned int x2,
    unsigned int y1,
    unsigned int y2,
    unsigned char color
);
void fillRect(
    unsigned int x1,
    unsigned int x2,
    unsigned int y1,
    unsigned int y2,
    unsigned char color
);

void waitVsync();

unsigned short getBufferSize(void);


#endif
