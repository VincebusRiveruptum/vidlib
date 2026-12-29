/*
 *  VGA-VESA Simple DOS Driver library 
 *  Vincebus Riveruptum - 2026
 *  
 *  Free to use. Currently on a experimental stage.
 *
 *  The author is not responsible for any damages caused by
 *  misuse of this program.
*/

#include "vidlib.h"

/* GLOBALS ================================================================= */

VbeInfoStructure *vbe_info = NULL;
VbeModeInfo *vbe_mode_info = NULL;

static uint16_t vbe_seg = 0;   /* buffer real-mode segment  */
static uint16_t vbe_sel = 0;   /* selector used to free it  */

static uint16_t vbe_mode_seg = 0;   /* buffer real-mode segment  */
static uint16_t vbe_mode_sel = 0;   /* selector used to free it  */

unsigned short *textmemptr = (unsigned short *)0xB8000;
unsigned char *graphmemptr = (unsigned char *)0xA0000;
unsigned char graph_aux_buffer[64000]; /* 13h double buffering*/

unsigned char video_cols = 80;
unsigned char video_rows = 25;
unsigned char current_cursor_x = 0;
unsigned char current_cursor_y = 0;

unsigned char current_mode = MODE_80X25;

bool enable_page_flipping = true;
unsigned char current_page = 0;
unsigned char next_page = 1;
unsigned long page_offsets[NUM_PAGES];

char *mode_dict[_VIDREGS_LEN] = {
    "80x25",
    "80x43",
    "80x50",
    "80x60",
    "132x25",
    "132x43",
    "132x50",
    "132x60",
    "13h",
    "X",
};

void (*fptrPutPixel)(unsigned int,unsigned int, unsigned char) = NULL;
unsigned char (*fptrGetPixel)(unsigned int,unsigned int) = NULL;
void (*fptrFlipPage)(void) = NULL;
void (*fptrDrawRect)(
    unsigned int,
    unsigned int,
    unsigned int,
    unsigned int,
    unsigned char
) = NULL;
void (*fptrFillRect)(
    unsigned int,
    unsigned int,
    unsigned int,
    unsigned int,
    unsigned char
) = NULL;

void (*fptrClearScreen)(unsigned char) = NULL;

static void _clearVramModeX(void);
static int _clipRect(
    unsigned int *x1,
    unsigned int *x2,
    unsigned int *y1,
    unsigned int *y2
);
/* FUNCTIONS =============================================================== 
    0x1114 -> 8x16 font 
    0x1112 -> 8x8 font
*/

_vidTextRegs _vidregs[_VIDREGS_LEN] = {
    {0x1202, 0x30, 0x1114, 80, 25},     /* 80x25*/
    {0x1201, 0x30, 0x1112, 80, 43},     /* 80x43*/
    {0x1202, 0x30, 0x1112, 80, 50},     /* 80x50*/
    {0x4F02, 0x8108, 0x1112, 80, 60},   /* 80x60*/
    {0x4F02, 0x8109, 0x1112, 132, 25},  /* 132x25*/
    {0x4F02, 0x810A, 0x1112, 132, 43},  /* 132x43*/
    {0x4F02, 0x810B, 0x1112, 132, 50},  /* 132x50*/
    {0x4F02, 0x810C, 0x1112, 132, 60}   /* 132x60*/
};

_vidTextRegs * getModeRegs(VideoMode videomode){
    switch(videomode){
        case MODE_80X25:
            return &_vidregs[0];
        case MODE_80X43:
            return &_vidregs[1];
        case MODE_80X50:
            return &_vidregs[2];
        case MODE_80X60:
            return &_vidregs[3];
        case MODE_132X25:
            return &_vidregs[4];
        case MODE_132X43:
            return &_vidregs[5];
        case MODE_132X50:
            return &_vidregs[6];
        case MODE_132X60:
            return &_vidregs[7];
        default:
            return &_vidregs[0];
    }

    return &_vidregs[0];
}

_vidTextRegs * getCurrentTextMode(){
    union REGS regs;
    int mode;

    memset(&regs, 0, sizeof(union REGS));

    regs.h.ah = 0x0F;
    int386(0x10, &regs, &regs);

    mode = regs.h.al;

    printf("Mode: %d\n", mode);

    return &_vidregs[0];
}

void unProtectCRTC(void) {
    int v;
    outp(CRTC_ADDR, 0x11);           /* Index = 11h */
    v = inp(CRTC_ADDR + 1);          /* Read from 3d5h */
    v = v & 0x7F;                    /* Set bit 7 to 0 */
    outp(CRTC_ADDR, 0x11);           /* Index = 11h again */
    outpw(CRTC_ADDR, 0x11 | (v << 8)); /* Write to unprotect */
}

/* Returns the value contained in the specified register. */
unsigned char registerIn(int controller, char index) {
    unsigned char value;

    switch (controller) {
        case MISC_ADDR:
            value = inp(0x3cc);
            break;

        case ATTR_ADDR:
            inp(STATUS_ADDR);         /* Reset flip-flop */
            outp(ATTR_ADDR, index);
            value = inp(ATTR_ADDR + 1);
            break;

        case SEQU_ADDR:
        case GRAC_ADDR:
        case CRTC_ADDR:
        case CHIPSTECH_ADDR:
            outp(controller, index); /* Set index */
            value = inp(controller + 1);
            break;

        case VGAENABLE_ADDR:
        default:
            value = inp(controller); /* Default case */
            break;
    }

    outp(ATTR_ADDR, 0x20); /* Allow screen writes */
    return value;          /* Return the value */
}

/* Writes the value to the specified register.*/
void registerOut(int controller, char index, unsigned char value) {
    switch (controller) {
        case ATTR_ADDR:
            inp(STATUS_ADDR);               /* Reset flip-flop */
            outp(ATTR_ADDR, index);
            outp(ATTR_ADDR, value);         /* Write value */
            break;

        case SEQU_ADDR:
            if (index == 1) {
                outpw(SEQU_ADDR, 0x0100);            /* Reset sequencer */
                outpw(SEQU_ADDR, (value << 8) | 1);  /* Write value */
                outpw(SEQU_ADDR, 0x0300);            /* Restore sequencer */
                break;
            }
        case GRAC_ADDR:
        case CRTC_ADDR:
        case CHIPSTECH_ADDR:
            outpw(controller, (index | (value << 8)));
            break;

        case MISC_ADDR:
        case VGAENABLE_ADDR:
        default:
            outp(controller, value);  /* Write to port */
            break;
    }

    outp(ATTR_ADDR, 0x20);  /* Allow screen writes */
}

void setTextMode(VideoMode videomode, bool clear){
    union REGS regs;
    int result = 0;
    
    _vidTextRegs *regsdata = NULL;
    
    memset(&regs, 0, sizeof(union REGS));

    /* No pixel drawing in text modes */
    fptrPutPixel = NULL;
    fptrGetPixel = NULL;
    fptrFlipPage = NULL;
    fptrDrawRect = NULL;
    fptrFillRect = NULL;
    fptrClearScreen = NULL;

    regsdata = getModeRegs(videomode);

    /* Set function AH=12h, AL=02h for 400 scandlines 
    regs.x.eax = 0x1202;
    */
    regs.x.eax = regsdata->eax_scanlines;

    /* Set BL=30h for Select Vertical Res. subroutine. 
    regs.h.bl = 0x1202;
    */
    regs.x.ebx = regsdata->ebx_vertres;

    int386(0x10, &regs, &regs);
    
    /* AX=0003h -> Clear screen, 0083h -> Do not clear. */
    if(videomode < MODE_80X60){
        regs.x.eax = 
            (clear == true) ? 0x0003 : 0x0083;
        int386(0x10, &regs, &regs);            
    }
    
    /* AH=11h, AL=14h, Load 8x16h ROM font. */
    regs.x.eax = regsdata->eax_fontsize;

    /* BL=0h Font block zero. */
    regs.h.bl = 0x0;
    int386(0x10, &regs, &regs);

    /* Set row and col sizes for metadata*/
    video_cols = regsdata->cols;
    video_rows = regsdata->rows;

    current_mode = videomode;
}

void setVideoMode13(){
    union REGS regs;

    memset(&regs, 0, sizeof(union REGS));

    regs.x.eax = 0x0013;
    int386(0x10, &regs, &regs);    

    current_mode = MODE_13h;

    /*  Checks wether page_flipping is on or not for double
        buffering...
    */
    if(enable_page_flipping){
        memset(graph_aux_buffer, 0, 64000);
    }

    setGraphFunctionPtr(MODE_13h);
}

void putPixelMode13(unsigned int x, unsigned int y, unsigned char color){
    unsigned char *dst = NULL;

    dst = enable_page_flipping ? graph_aux_buffer : graphmemptr;
    dst[(y << 8) + (y << 6) + x] = color;          /* y * 320 + x */
}

/* Or double buffering better said ...*/
void flipPageMode13(){
    waitVsync();

    if (!enable_page_flipping)
        return;

    memcpy(graphmemptr, graph_aux_buffer, 64000);
}

/* Clears the back buffer with double buffering, otherwise the screen. */
void clearScreenMode13(unsigned char color){
    unsigned char *dst = NULL;

    dst = enable_page_flipping ? graph_aux_buffer : graphmemptr;
    memset(dst, color, VID_WIDTH * VID_HEIGHT);
}

unsigned char getPixelMode13(unsigned int x, unsigned int y){
    unsigned char *src = NULL;

    src = enable_page_flipping ? graph_aux_buffer : graphmemptr;
    return src[(y << 8) + (y << 6) + x];           /* y * 320 + x */
}

/* Fills [x1, x2) x [y1, y2), one memset per row. */
void fillRectMode13(
    unsigned int x1,
    unsigned int x2,
    unsigned int y1,
    unsigned int y2,
    unsigned char color
) {
    unsigned int y = 0;
    unsigned char *dst = NULL;

    if (!_clipRect(&x1, &x2, &y1, &y2))
        return;

    dst = enable_page_flipping ? graph_aux_buffer : graphmemptr;

    for (y = y1; y < y2; y++) {
        memset(dst + (y << 8) + (y << 6) + x1, color, x2 - x1);
    }
}

/* Outline of [x1, x2) x [y1, y2). */
void drawRectMode13(
    unsigned int x1,
    unsigned int x2,
    unsigned int y1,
    unsigned int y2,
    unsigned char color
) {
    unsigned int y = 0;
    unsigned char *dst = NULL;

    if (!_clipRect(&x1, &x2, &y1, &y2))
        return;

    dst = enable_page_flipping ? graph_aux_buffer : graphmemptr;

    fillRectMode13(x1, x2, y1, y1 + 1, color);      /* top    */
    fillRectMode13(x1, x2, y2 - 1, y2, color);      /* bottom */

    for (y = y1; y < y2; y++) {
        dst[(y << 8) + (y << 6) + x1] = color;      /* left   */
        dst[(y << 8) + (y << 6) + x2 - 1] = color;  /* right  */
    }
}


void setVideoModeX(){
    int i = 0;

    setVideoMode13();

    outpw(CRTC_ADDR, 0x0011);
    outpw(SEQU_ADDR, 0x0604);
    outpw(CRTC_ADDR, 0xE317);
    outpw(CRTC_ADDR, 0x0014);
    outpw(SEQU_ADDR, 0x0F02);

    for (i = 0; i < NUM_PAGES; i++) {
        page_offsets[i] = (unsigned long)i * PAGE_SIZE;
    }

    _clearVramModeX();
    current_mode = MODE_X;

    setGraphFunctionPtr(MODE_X);
}

void setGraphFunctionPtr(VideoMode mode){
    switch(mode){
        case MODE_X:
            fptrPutPixel = &putPixelModeX;
            fptrGetPixel = &getPixelModeX;
            fptrFlipPage = &flipPageModeX;
            fptrDrawRect = &drawRectModeX;
            fptrFillRect = &fillRectModeX;
            fptrClearScreen = &clearScreenModeX;
            break;
        case MODE_13h:
        default:
            fptrPutPixel = &putPixelMode13;
            fptrGetPixel = &getPixelMode13;
            fptrFlipPage = &flipPageMode13;
            fptrDrawRect = &drawRectMode13;
            fptrFillRect = &fillRectMode13;
            fptrClearScreen = &clearScreenMode13;
            break;
    }
}


void setPage(unsigned char page){
    unsigned short start_addr = 0;

    start_addr = (unsigned short)page_offsets[page];

    outpw(CRTC_ADDR, (unsigned short)(0x0C | (start_addr & 0xFF00)));
    outpw(
        CRTC_ADDR,
        (unsigned short)(0x0D | ((start_addr << 8) & 0xFF00))
    );
}

void flipPageModeX(){
    waitVsync();
    setPage(next_page);
    current_page = next_page;
    next_page = (current_page + 1) % NUM_PAGES;
}

static void _clearVramModeX(void){
    /* Map Mask = 0Fh: all 4 planes at once. 64KB per plane covers
       every page (NUM_PAGES * PAGE_SIZE = 48000 bytes). */
    outpw(SEQU_ADDR, 0x0F02);
    memset(graphmemptr, 0, 0x10000);
}

/*
    Clears the page being drawn: the back page with page flipping,
    otherwise page 0. Map Mask 0Fh writes the 4 planes at once, so
    PAGE_SIZE bytes cover the 320x200 pixels of one page.
*/
void clearScreenModeX(unsigned char color){
    unsigned long page_offs = 0;

    page_offs = enable_page_flipping ? page_offsets[next_page] : 0;

    outpw(SEQU_ADDR, 0x0F02);
    memset(graphmemptr + page_offs, color, PAGE_SIZE);
}

void selectPlaneModeX(unsigned char plane){
    outp(SEQU_ADDR, 0x02);
    outp(SEQU_ADDR + 1, (unsigned char)(0x01 << plane));
}

void putPixelModeX(unsigned int x, unsigned int y, unsigned char color){
    unsigned long offs = 0;

    selectPlaneModeX((unsigned char)(x & 3));

    if (enable_page_flipping == 1) {
        offs = (unsigned long)((y << 6) + (y << 4) + (x >> 2)) +
            page_offsets[next_page];
    } else {
        offs = (unsigned long)((y << 6) + (y << 4) + (x >> 2));
    }

    /*v_putPixelASM(offs, (unsigned char)color);*/
    *(graphmemptr + offs) = color;
}

unsigned char getPixelModeX(unsigned int x, unsigned int y){
    unsigned long offs; 

    if (enable_page_flipping == 1) {
        offs = (unsigned long)((y << 6) + (y << 4) + (x >> 2)) +
            page_offsets[next_page];
    } else {
        offs = (unsigned long)((y << 6) + (y << 4) + (x >> 2));
    }

    return *(graphmemptr + offs);
}

/* Outline of [x1, x2) x [y1, y2). */
void drawRectModeX(
    unsigned int x1,
    unsigned int x2,
    unsigned int y1,
    unsigned int y2,
    unsigned char color
) {
    unsigned int y = 0;

    if (!_clipRect(&x1, &x2, &y1, &y2))
        return;

    fillRectModeX(x1, x2, y1, y1 + 1, color);       /* top    */
    fillRectModeX(x1, x2, y2 - 1, y2, color);       /* bottom */

    for (y = y1; y < y2; y++) {
        putPixelModeX(x1, y, color);                /* left   */
        putPixelModeX(x2 - 1, y, color);            /* right  */
    }
}

/*
    Fills [x1, x2) x [y1, y2). Each byte holds 4 pixels (one per plane),
    so the first and last byte of every row are written with a partial
    plane mask and the bytes in between with all planes at once.
*/
void fillRectModeX(
    unsigned int x1,
    unsigned int x2,
    unsigned int y1,
    unsigned int y2,
    unsigned char color
) {
    unsigned int y = 0;
    unsigned int first_byte = 0;
    unsigned int last_byte = 0;
    unsigned int mid_bytes = 0;
    unsigned long page_offs = 0;
    unsigned char left_mask = 0;
    unsigned char right_mask = 0;
    unsigned char *row = NULL;

    if (!_clipRect(&x1, &x2, &y1, &y2))
        return;

    first_byte = x1 >> 2;
    last_byte = (x2 - 1) >> 2;
    left_mask = (unsigned char)((0x0F << (x1 & 3)) & 0x0F);
    right_mask = (unsigned char)(0x0F >> (3 - ((x2 - 1) & 3)));
    page_offs = enable_page_flipping ? page_offsets[next_page] : 0;

    if (first_byte == last_byte) {
        left_mask &= right_mask;
    } else {
        mid_bytes = last_byte - first_byte - 1;
    }

    for (y = y1; y < y2; y++) {
        row = graphmemptr + page_offs + (y << 6) + (y << 4);

        outpw(SEQU_ADDR, (unsigned short)((left_mask << 8) | 0x02));
        row[first_byte] = color;

        if (first_byte == last_byte)
            continue;

        if (mid_bytes) {
            outpw(SEQU_ADDR, 0x0F02);
            memset(row + first_byte + 1, color, mid_bytes);
        }

        outpw(SEQU_ADDR, (unsigned short)((right_mask << 8) | 0x02));
        row[last_byte] = color;
    }
}

/*
    Clamps [x1, x2) x [y1, y2) to the screen.
    Returns 0 when nothing is left to draw.
*/
static int _clipRect(
    unsigned int *x1,
    unsigned int *x2,
    unsigned int *y1,
    unsigned int *y2
) {
    if (*x2 > VID_WIDTH) *x2 = VID_WIDTH;
    if (*y2 > VID_HEIGHT) *y2 = VID_HEIGHT;

    if (*x1 >= *x2 || *y1 >= *y2)
        return 0;

    return 1;
}

void waitVsync(){
    while(inp(STATUS_ADDR) & 0x08);
    while(!(inp(STATUS_ADDR) & 0x08));
}

void setPal(
    char color,
    unsigned char r,
    unsigned char g,
    unsigned char b
    
) {
    outp(0x3C8, (unsigned char)color);
    outp(0x3C9, r);
    outp(0x3C9, g);
    outp(0x3C9, b);
}

/* ======================================================== */
/* TOP LAYER FUNCTIONS                                      */
/* ======================================================== */

/* Retrievs mode support and if succesful, returns mode infromation */
/* Uses INT 0x10 - SUB 0x4F01                                       */
int checkVBEMode(VideoMode mode){
    int status = 0;
    RMREGS rm;
    int vidmode;
    VbeModeInfo *tmp = NULL;

    vbe_mode_info = NULL;

    if((mode < MODE_80X60) || (mode >= MODE_13h))
        return 1;

    memset(&rm, 0, sizeof(rm));

    vidmode = _vidregs[mode].ebx_vertres & 0x1FF;

    if (!vbe_mode_seg && !dpmi_dos_alloc(512 / 16, &vbe_mode_seg, &vbe_mode_sel))
        return 0;

    tmp = (VbeModeInfo*)((uint32_t)vbe_mode_seg << 4);
    memset(tmp, 0 , 512);

    rm.eax = 0x4F01;
    rm.ecx = vidmode;
    rm.es = vbe_mode_seg;
    rm.edi = 0;

    dpmi_real_int(0x10, &rm);

    status = (rm.eax & 0xFFFF) == 0x004F;
    
    if(status == 1)
        vbe_mode_info = tmp;

    return status;
}

/* Retrives current adapter VBE info.   */
/* Uses INT 0x10 - SUB 0x4F00           */
int getVBEInfo(void) {
    RMREGS rm;
    VbeInfoStructure *buf;

    vbe_info = NULL;

    if (!vbe_seg && !dpmi_dos_alloc(512 / 16, &vbe_seg, &vbe_sel))
        return 0;

    /* DOS/4GW: the first MB is identity-mapped (1:1) in the flat model. */
    buf = (VbeInfoStructure *)((uint32_t)vbe_seg << 4);

    memset(buf, 0, 512);
    memcpy(buf->signature, "VBE2", 4);   /* request extended VBE 2.0+ info */

    memset(&rm, 0, sizeof rm);
    rm.eax = 0x4F00;
    rm.es  = vbe_seg;
    rm.edi = 0;

    if (!dpmi_real_int(0x10, &rm) ||
        (rm.eax & 0xFFFF) != 0x004F ||
        memcmp(buf->signature, "VESA", 4) != 0) {
        return 0;                              /* no VBE support */
    }

    vbe_info = buf;                            /* publish only if valid */
    return 1;
}

int setVideoMode(VideoMode videomode, bool clear){
    if(!checkVBEMode(videomode)){
        fprintf(stderr, "Video mode not supported.\n");
        return 0;
    }

    if(videomode < MODE_13h){
        setTextMode(videomode, clear);
    }else{
        switch(videomode){
            case MODE_13h:
                setVideoMode13();
                break;
            case MODE_X:
                setVideoModeX();
                break;
            default:
                return 0;
        }
    }

    return 1;
}

void clearBuffer(unsigned short *buffer){
    int i = 0;
    int size = 0;

    if (!buffer) {
        return;
    }

    size = (int)getBufferSize();
    while (i < size) {
        buffer[i] = 0x0720;
        i++;
    }
}

void putCursor(unsigned char x, unsigned char y){
    unsigned short temp = 0;

    current_cursor_x = x;
    current_cursor_y = y;
    temp = (unsigned short)(current_cursor_y * video_cols + current_cursor_x);

    outp(0x3D4, 14);
    outp(0x3D5, (unsigned char)(temp >> 8));
    outp(0x3D4, 15);
    outp(0x3D5, (unsigned char)temp);
}

/* Draws pixel on screen */
void putPixel(unsigned int x, unsigned int y, unsigned char color){
    if (!fptrPutPixel)
        return;

    fptrPutPixel(x, y, color);
}

/* Gets pixel on screen */
unsigned char getPixel(unsigned int x, unsigned int y){
    if (!fptrGetPixel)
        return 0;

    return fptrGetPixel(x, y);
}

/* Flip page */
void flipPage(void){
    if (!fptrFlipPage)
        return;

    fptrFlipPage();
}

/* Clear screen */
void clearScreen(unsigned char color){
    if (!fptrClearScreen)
        return;

    fptrClearScreen(color);
}

/* Draw rect */
void drawRect(
    unsigned int x1,
    unsigned int x2,
    unsigned int y1,
    unsigned int y2,
    unsigned char color
){
    if (!fptrDrawRect)
        return;

    fptrDrawRect(x1, x2, y1, y2, color);
}

/* Fill rect */
void fillRect(
    unsigned int x1,
    unsigned int x2,
    unsigned int y1,
    unsigned int y2,
    unsigned char color
){
    if (!fptrFillRect)
        return;

    fptrFillRect(x1, x2, y1, y2, color);
}

unsigned short getBufferSize(void){
    return (unsigned short)(video_cols * video_rows);
}
/* ==================================================================*/
/* ==================================================================*/
/* ==================================================================*/

#ifdef STANDALONE

void printSampleText(){
    printf("\n");
    printf("Lorem ipsum dolor sit amet consectetur adipiscing elit.\n");
    printf("Quisque faucibus ex sapien vitae pellentesque sem placerat.\n"); 
    printf("In id cursus mi pretium tellus duis convallis.\n");
}

void displayVBEInfo(){
    if(vbe_info == NULL){
        fprintf(stderr, "No VBE info available yet.\n");
        return;
    }

    printf("Version : %u.%u\n", vbe_info->version >> 8, vbe_info->version & 0xFF);
    printf("OEM : %s\n", rm_ptr(vbe_info->oem));
    printf("Video memory : %u KB \n", (unsigned)vbe_info->video_memory * 64);
    if (vbe_info->version >= 0x0200) {
        printf("Software Rev. : %04X\n", vbe_info->software_rev);
        printf("Vendor : %s\n", rm_ptr(vbe_info->vendor));
        printf("Product Name : %s\n", rm_ptr(vbe_info->product_name));
        printf("Product Rev. : %s\n", rm_ptr(vbe_info->product_rev));
    }
}

void drawTestShapes(){
    int i = 0;
    clock_t start, end;
    float angle;
    unsigned long page_offs = 0;

    if(current_mode == MODE_X){
        page_offs = enable_page_flipping ? page_offsets[0] : 0;

        outpw(SEQU_ADDR, 0x0F02);
        memset(graphmemptr + page_offs, 0, PAGE_SIZE);

        page_offs = enable_page_flipping ? page_offsets[1] : 0;

        outpw(SEQU_ADDR, 0x0F02);
        memset(graphmemptr + page_offs, 0, PAGE_SIZE);

        page_offs = enable_page_flipping ? page_offsets[2] : 0;

        outpw(SEQU_ADDR, 0x0F02);
        memset(graphmemptr + page_offs, 0, PAGE_SIZE);

        page_offs = enable_page_flipping ? page_offsets[3] : 0;

        outpw(SEQU_ADDR, 0x0F02);
        memset(graphmemptr + page_offs, 0, PAGE_SIZE);
    }else{
        clearScreen(0);
    }

    for(i=0; i<64000; i++){
        putPixel(
            (unsigned int)((rand() % 320)), 
            (unsigned int)((rand() % 200)), 
            15
        );

        if ((i % 320) == 0)      /* 320 píxeles por fotograma */
            flipPage();
    }
    flipPage();

    /* Animation test - page flipping - double buffering */
    start = clock();

    i=0;
    
    clearScreen(15);

    do{
        angle = i * (3.14159 / 180);
        putPixel(
            ((70*sin(angle))+160), 
            ((70*cos(angle))+100), 
            6
        );
        putPixel(
            ((70*sin(angle))+160)-1, 
            ((70*cos(angle))+100), 
            6
        );
        putPixel(
            ((70*sin(angle))+160)+1, 
            ((70*cos(angle))+100), 
            6
        );
        putPixel(
            ((70*sin(angle))+160), 
            ((70*cos(angle))+100)-1, 
            6
        );
        putPixel(
            ((70*sin(angle))+160), 
            ((70*cos(angle))+100)+1, 
            6
        );

        end = clock();
        i = i % 360;
        i++;

        flipPage();
        clearScreen(15);
    }while(end < (start + (6 * CLOCKS_PER_SEC)));
    
    
    drawRect(100,180,30,90, 8);
    drawRect(190,280,70,150, 5);
    flipPage();
}

void displayVBEModeInfo(){
    if(vbe_mode_info == NULL){
        fprintf(stderr, "No current VBE Mode info available yet.\n");
        return;
    }

    printf("rModeAttrs : %d\n", vbe_mode_info->rModeAttrs);
    printf("rWinAAttrs : %d\n", vbe_mode_info->rWinAAttrs);
    printf("rWinBAttrs : %d\n", vbe_mode_info->rWinBAttrs);
    printf("wWinGran : %d\n", vbe_mode_info->wWinGran);
    printf("wWinSize : %d\n", vbe_mode_info->wWinSize);
    printf("wWinASeg : %d\n", vbe_mode_info->wWinASeg);
    printf("wWinBSeg : %d\n", vbe_mode_info->wWinBSeg);
    printf("pfWinFnPtr : 0x%08x\n", vbe_mode_info->pfWinFnPtr);
    printf("wScanLineSiz : %d\n", vbe_mode_info->wScanLineSiz);
    printf("wHorizRes : %d\n", vbe_mode_info->wHorizRes);
    printf("wVertRes : %d\n", vbe_mode_info->wVertRes);
    printf("bCharWide : %d\n", vbe_mode_info->bCharWide);
    printf("bCharHigh : %d\n", vbe_mode_info->bCharHigh);
    printf("bPlaneCnt : %d\n", vbe_mode_info->bPlaneCnt);
    printf("bBankCnt : %d\n", vbe_mode_info->bBankCnt);
    printf("bMemModel : %d\n", vbe_mode_info->bMemModel);
    printf("bBankSize : %d\n", vbe_mode_info->bBankSize);
}

int main(){
    char key = 0;
    int i=0;
    int cflag = 0;

    srand((unsigned)time(NULL));

    enable_page_flipping = 1;

    printf("\nText mode testing routine, by Vincebus Riveruptum. 2026\n\n");
    
    if (!getVBEInfo())
        fprintf(stderr, "VBE not available.\n");

    displayVBEInfo();
    
    printf("\nPress any key to cycle text mode...");

    fflush(stdout);

    key = getch();

    while(key != 27 ){ /* ESC*/
        i = i % _VIDREGS_LEN;
        
        cflag = setVideoMode(i, true);
        
        if(!cflag){
            printf("Mode %s - [%d]\n", mode_dict[i], i);
            fprintf(stderr, "Mode not supported.\n");
        }else{
            printf("Mode %s - [%d]\n", mode_dict[i], i);
            printSampleText();
            displayVBEModeInfo();
        }

        if((i == MODE_13h) || (i == MODE_X)){
            drawTestShapes();
        }

        key = getch();

        if(key == 27) continue;

        i++;
    }

    setTextMode(MODE_80X25, true);

    dpmi_dos_free(vbe_sel);
    dpmi_dos_free(vbe_mode_sel);

    printf("Test finished.\n");

    return 0;
}

#endif
