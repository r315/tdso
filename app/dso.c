#include <string.h>
#include "board.h"
#include "config.h"
#include "dso.h"
#include "tdso_util.h"
#include "capture.h"
#include "control.h"
#include "power.h"
#include "measure.h"
#include "libbutton.h"
#include "liblcd.h"
#include "lib2d.h"


static Dso dso;
static const uint16_t tbases[] =  {25, 50, 100, 250, 500, TB_1MS, 2500, 5000, 10000, 25000, 50000};  //us values
static const uint16_t vscales[] = {500, VS_1V , 2000, 5000};//{10, 20, 50, 100, 200, 500, VS_1V , 2000, 5000};  //mV values

static const uint8_t tgmodes[] = {TRIGGER_AUTO, TRIGGER_NORMAL, TRIGGER_SINGLE};

typedef struct {
    uint8_t edge;
    uint8_t w;
    uint8_t h;
    const uint8_t *rows;
} TriggerIcon;

static const uint8_t tg_rising_rows[] = {0x1e,0x10,0x10,0x10,0x38,0x7c,0xfe,0x10,0x10,0x10,0xf0};
static const uint8_t tg_falling_rows[] = {0xf0,0x10,0x10,0x10,0xfe,0x7c,0x38,0x10,0x10,0x10,0x1e};
static const TriggerIcon tg_rising_icon = {TRIGGER_RISING_EDGE, 7, 11, tg_rising_rows};
static const TriggerIcon tg_falling_icon = {TRIGGER_FALLING_EDGE, 7, 11, tg_falling_rows};

static const uint8_t schannels[] = {DSO_SIGNAL0_CHANNEL};
static int16_t samples[DSO_MAX_SAMPLES];
static int16_t screenwave[DSO_GRID_W + 1];
static uint8_t screenwave_valid;
/* Double buffers: the next area can be prepared while DMA transfers the
 * previous one to the LCD. */
static uint16_t vslice_buf[2][DSO_GRID_H];
static uint8_t vslice_slot;
static uint16_t rowbuf[2][DSO_GRID_W];
static uint8_t row_slot;
#if DSO_ENABLE_MEASUREMENTS
static MeasureResult measurement;
#endif

static uint16_t *DSO_NextVSlice(void){
    vslice_slot ^= 1;
    return vslice_buf[vslice_slot];
}

static uint16_t *DSO_NextRowBuf(void){
    row_slot ^= 1;
    return rowbuf[row_slot];
}

uint8_t DSO_ShowMenu(Menu *dm);
void DSO_HideMenu(Menu *dm);
uint8_t DSO_MenuSelector(void*);
uint8_t DSO_ChannelMoveVpos(void*);
uint8_t DSO_SelectHpos(void*);
uint8_t DSO_SelectTrigger(void*);
uint8_t DSO_ChannelVscale(void*);
uint8_t DSO_SelectTbase(void*);
uint8_t DSO_TriggerLevel(void*);
uint8_t DSO_TriggerMode(void*);
uint8_t DSO_TriggerEdge(void*);
void DSO_TriggerStatus(uint8_t tgs);

Menuentry tmenu [] = {
    {"Level", NULL, DSO_TriggerLevel},
    {"Auto", (void*)(tgmodes), DSO_TriggerMode},
    {"Normal", (void*)(tgmodes + 1), DSO_TriggerMode},
    {"Single", (void*)(tgmodes + 2), DSO_TriggerMode},
    {"Rising", (void*)&tg_rising_icon, DSO_TriggerEdge},
    {"Falling", (void*)&tg_falling_icon, DSO_TriggerEdge},
};

Menu triggermenu = {
  .x = 192,
  .y = 5,
  .w = 104,
  .h = sizeof(tmenu)/sizeof(Menuentry) * DSO_MENU_ITEM_H + DSO_MENU_CHROME_H,
  .title = "TRIGGER",
  .items = tmenu,
  .nitems = sizeof(tmenu)/sizeof(Menuentry),
  .fcolor = DSO_MENU_FG,
  .bcolor = DSO_MENU_BG,
  .sfcolor = DSO_MENU_SEL_FG,
  .sbcolor = DSO_MENU_SEL_BG,
  .select = 0,
  .visible = OFF
};

Menuentry fmenu [] = {
    {"T/Div",NULL, DSO_SelectTbase},
    {"H Pos",NULL, DSO_SelectHpos},
    {"Trigger",(void*)&triggermenu,DSO_MenuSelector},
    {"V/Div",(void*)(schannels+0),DSO_ChannelVscale},
    {"V Pos",(void*)(schannels+0),DSO_ChannelMoveVpos}
};

Menu mainmenu = {
  .x = 192,
  .y = 5,
  .w = 104,
  .h = sizeof(fmenu)/sizeof(Menuentry) * DSO_MENU_ITEM_H + DSO_MENU_CHROME_H,
  .title = "MENU",
  .items = fmenu,
  .nitems = sizeof(fmenu)/sizeof(Menuentry),
  .fcolor = DSO_MENU_FG,
  .bcolor = DSO_MENU_BG,
  .sfcolor = DSO_MENU_SEL_FG,
  .sbcolor = DSO_MENU_SEL_BG,
  .select = 0,
  .visible = OFF
};

static uint8_t DSO_MenuVisible(void)
{
    return mainmenu.visible || triggermenu.visible;
}

/* ---------- grid background helpers ---------- */
static inline uint16_t DSO_GridBasePixel(uint16_t x, int16_t ly)
{
    const uint16_t cx = DSO_GRID_W / 2;

    if(x == cx - 1 || x == cx + 1){
        if((ly % DSO_GRID_DOT_SPACE) == 0)
            return DSO_GRID_AXIS_COLOR;
        return DSO_GRID_BG;
    }

    if(x != 0 && (x % (DSO_GRID_W / DSO_GRID_H_DIVISIONS)) == 0){
        if((ly % DSO_GRID_DOT_SPACE) == 0 || ly == -1 || ly == 1)
            return DSO_GRID_COLOR;
        return DSO_GRID_BG;
    }

    if((x % DSO_GRID_DOT_SPACE) == 0){
        if(ly == -1 || ly == 1)
            return DSO_GRID_AXIS_COLOR;
        if((ly % (DSO_GRID_H / DSO_GRID_V_DIVISIONS)) == 0)
            return DSO_GRID_COLOR;
    }
    return DSO_GRID_BG;
}

static inline uint16_t DSO_GridPixel(uint16_t x, int16_t ly)
{
    uint16_t c = DSO_GridBasePixel(x, ly);
    if(ly == dso.trigger.pos && (x & 7u) < 4u)
        c = DSO_TRIGGER_LINE_COLOR;
    return c;
}

static void DSO_DrawTriggerRow(int16_t pos, uint8_t dash)
{
    uint16_t x;
    uint16_t *p;

    if(pos < -(DSO_GRID_H / 2) || pos > (DSO_GRID_H / 2))
        return;

    p = DSO_NextRowBuf();
    for(x = 0; x < DSO_GRID_W; x++){
        uint16_t c = DSO_GridBasePixel(x, pos);
        if(dash && ((x & 7u) < 4u))
            c = DSO_TRIGGER_LINE_COLOR;
        p[x] = c;
    }
    LCD_WriteArea(DSO_GRID_ORIGIN_X, pos + DSO_GRID_CENTER,
                  DSO_GRID_W, 1, p);
}

static void DSO_ClampSlice(int16_t *lo, int16_t *hi)
{
    if(*hi < -(DSO_GRID_H / 2))
        *lo = *hi = -(DSO_GRID_H / 2);
    if(*lo > (DSO_GRID_H / 2))
        *lo = *hi = (DSO_GRID_H / 2);
    if(*lo < -(DSO_GRID_H / 2))
        *lo = -(DSO_GRID_H / 2);
    if(*hi > (DSO_GRID_H / 2))
        *hi = (DSO_GRID_H / 2);
}

/* Redraw one column of grid background, optionally with a trace between
 * trace_lo and trace_hi (coordinates relative to the grid center). */
static void DSO_DrawColumn(uint16_t x, int16_t lo, int16_t hi,
                           int16_t trace_lo, int16_t trace_hi, uint16_t color)
{
    int16_t ly;
    uint16_t *start = DSO_NextVSlice();
    uint16_t *p = start;

    DSO_ClampSlice(&lo, &hi);
    for(ly = lo; ly <= hi; ly++){
        uint16_t c = DSO_GridPixel(x, ly);
        if(trace_lo <= trace_hi && ly >= trace_lo && ly <= trace_hi)
            c = color;
        *p++ = c;
    }
    LCD_WriteArea(x + DSO_GRID_ORIGIN_X, lo + DSO_GRID_CENTER,
                  1, (uint16_t)(hi - lo + 1), start);
}

/* Restore a full column from the last rendered screenwave. */
static void DSO_RestoreWaveColumn(uint16_t x)
{
    int16_t a = screenwave[x];
    int16_t b = screenwave[x + 1];
    int16_t lo = (a < b) ? a : b;
    int16_t hi = (a < b) ? b : a;

    if(!screenwave_valid)
        lo = 1, hi = 0;

    DSO_DrawColumn(x, -(DSO_GRID_H / 2), (DSO_GRID_H / 2),
                   lo, hi, dso.channels[DSO_SIGNAL0_CHANNEL].color);
}

/* Restore only the band covered by the trace in one column. */
static void DSO_RestoreWaveSpan(uint16_t x)
{
    int16_t a = screenwave[x];
    int16_t b = screenwave[x + 1];
    int16_t lo = (a < b) ? a : b;
    int16_t hi = (a < b) ? b : a;

    if(!screenwave_valid)
        return;

    DSO_DrawColumn(x, lo, hi, lo, hi, dso.channels[DSO_SIGNAL0_CHANNEL].color);
}

static void DSO_DrawGrid(void)
{
    uint16_t x;

    for(x = 0; x < DSO_GRID_W; x++)
        DSO_DrawColumn(x, -(DSO_GRID_H / 2), (DSO_GRID_H / 2), 1, 0, 0);

    LCD_Rect(DSO_GRID_ORIGIN_X - 1, DSO_GRID_ORIGIN_Y - 1,
             DSO_GRID_W + 1, DSO_GRID_H + 1, DSO_GRID_FRAME_COLOR);
}

void DSO_ClearGrid(void)
{
    LCD_FillRect(DSO_GRID_ORIGIN_X, DSO_GRID_ORIGIN_Y,
                 DSO_GRID_W, DSO_GRID_H, DSO_GRID_BG);
    DSO_DrawGrid();
}

/* ---------- horizontal position widget ---------- */
static void DSO_DrawHposWidget(void)
{
    uint16_t x0 = DSO_HPOS_ORIGIN_X - (DSO_HPOS_W / 2) - 2;
    uint16_t w = DSO_HPOS_W + 4;
    uint16_t y = DSO_HPOS_ORIGIN_Y + (DSO_HPOS_H / 2);
    uint16_t kx = (uint16_t)(DSO_HPOS_ORIGIN_X + dso.hpos -
                             (DSO_HPOS_BOX_W / 2));

    LCD_FillRect(x0, 0, w, DSO_TOPBAR_H - 1, DSO_PANEL_COLOR);
    LCD_Line(DSO_HPOS_ORIGIN_X - (DSO_HPOS_W / 2), y,
             DSO_HPOS_ORIGIN_X + (DSO_HPOS_W / 2), y, DSO_HPOS_COLOR);
    LCD_Line(DSO_HPOS_ORIGIN_X - (DSO_HPOS_W / 2), y - 3,
             DSO_HPOS_ORIGIN_X - (DSO_HPOS_W / 2), y + 3, DSO_HPOS_COLOR);
    LCD_Line(DSO_HPOS_ORIGIN_X + (DSO_HPOS_W / 2), y - 3,
             DSO_HPOS_ORIGIN_X + (DSO_HPOS_W / 2), y + 3, DSO_HPOS_COLOR);
    LCD_Line(DSO_HPOS_ORIGIN_X, y - 2, DSO_HPOS_ORIGIN_X, y + 2, DSO_HPOS_COLOR);
    LCD_FillRoundRect(kx, DSO_HPOS_ORIGIN_Y, DSO_HPOS_BOX_W, DSO_HPOS_H,
                      DSO_HPOS_BOX_COLOR);
}

void DSO_MoveHpos(int8_t dist)
{
    int16_t newpos = dso.hpos + dist;
    int16_t limit = (DSO_HPOS_W / 2) - (DSO_HPOS_BOX_W / 2);

    if(newpos < -limit)
        newpos = -limit;
    if(newpos > limit)
        newpos = limit;
    if(newpos == dso.hpos)
        return;

    dso.hpos = newpos;
    DSO_DrawHposWidget();
}

void DSO_DrawHpos(uint8_t hp)
{
    (void)hp;
    DSO_DrawHposWidget();
}

/**
  * @brief Draws triangle shape cursor indicating the channel position
  **/
void DSO_ChannelCursor(Channel *ch){
uint8_t a;
    if(!ch->active)
        return;

    for(a = 0; a < DSO_CURSOR_W; a++){
        LCD_FillRect(
            (DSO_GRID_ORIGIN_X - 2 - DSO_CURSOR_W) + a, // cursor is drawn 2 pixel before grid
            DSO_CURSOR_ORIGIN + ch->pos + a,            // Cursor center + offset
            1,                                          // 1 pixel line
            DSO_CURSOR_H - (a * 2),                     // each vline of triangle is 2px smaller than previous
            ch->color);
    }
}

void DSO_ChannelUpdateVpos(Dso *ds, uint8_t last, uint8_t nchannels){
uint8_t i;
    for(i = last; i < last + nchannels; i++){
        DSO_ChannelCursor(&ds->channels[(i+1)%nchannels]);
    }
}

uint8_t DSO_ChannelMoveVpos(void *data){
int8_t step = 0;
int16_t newpos;
Channel *ch;

    if(BUTTON_GetEvents() == BUTTON_PRESSED || BUTTON_GetEvents() == BUTTON_HOLD){
        dso.channel = *((uint8_t*)(data));
        switch(BUTTON_GetValue()){
            case BUTTON_LEFT:
                 step = -1;
                 break;
            case BUTTON_RIGHT:
                 step = 1;
                 break;

            case BUTTON_LEFT | BUTTON_LEFT2:
                 step = -4;
                 break;
            case BUTTON_RIGHT | BUTTON_RIGHT2:
                 step = 4;
                 break;
            case BUTTON_A:
                return ON;
            default:
                break;
        }


        ch = &dso.channels[dso.channel];
        newpos = ch->pos + step;

        if(newpos < -((DSO_GRID_H/2)) || newpos > ((DSO_GRID_H/2)))
            return OFF;

        LCD_FillRect((DSO_GRID_ORIGIN_X - 2 - DSO_CURSOR_W),
                DSO_CURSOR_ORIGIN + ch->pos,
                DSO_CURSOR_W,
                DSO_CURSOR_H,
                DSO_BACKGROUND);
        ch->pos = newpos;

        DSO_ChannelUpdateVpos(&dso, dso.channel, DSO_MAX_CHANNELS);
        CONTROL_SetVpos(&dso.channels[dso.channel]);
    }
    return OFF;
}

static void DSO_ReadoutBegin(uint8_t cell, uint16_t color)
{
    uint16_t x = cell * DSO_READOUT_CELL_W + DSO_READOUT_PAD_X;

    LCD_FillRect(x, DSO_READOUT_VALUE_Y,
                 DSO_READOUT_VALUE_W, LIB2D_GetFontHeight(),
                 DSO_PANEL_COLOR);
    LIB2D_SetColors(color, DSO_PANEL_COLOR);
    LIB2D_SetPos(x, DSO_READOUT_VALUE_Y);
}

static uint16_t DSO_BatteryColor(uint16_t mv)
{
    if(mv >= DSO_BATTERY_GOOD_MV)
        return DSO_GOOD_COLOR;
    if(mv >= DSO_BATTERY_WARN_MV)
        return DSO_WARN_COLOR;
    return DSO_ERROR_COLOR;
}

static void DSO_DrawBatteryValue(uint16_t mv, uint8_t valid)
{
    static uint16_t shown_tenths = 0xFFFF;
    static uint16_t shown_color = 0xFFFF;
    static uint8_t shown_valid;
    uint16_t tenths = valid ? (uint16_t)((mv + 50u) / 100u) : 0;
    uint16_t color = valid ? DSO_BatteryColor(mv) : DSO_TEXT_DIM_COLOR;
    uint16_t key = valid ? tenths : 0xFFFF;

    if(shown_valid == valid && shown_tenths == key && shown_color == color)
        return;
    shown_valid = valid;
    shown_tenths = key;
    shown_color = color;

    LCD_FillRect(DSO_BATTERY_X, DSO_BATTERY_Y,
                 DSO_BATTERY_W, LIB2D_GetFontHeight(), DSO_PANEL_COLOR);
    LIB2D_SetColors(color, DSO_PANEL_COLOR);
    LIB2D_SetPos(DSO_BATTERY_X, DSO_BATTERY_Y);
    if(valid)
        LIB2D_Print("%u.%uV", tenths / 10u, tenths % 10u);
    else
        LIB2D_Print("---V");
}

static void DSO_UpdateBattery(void)
{
    static uint32_t read_tick;
    static uint8_t have_reading;
    uint32_t now = GetTick();
    uint16_t mv;

    if(have_reading &&
       (uint32_t)(now - read_tick) < DSO_BATTERY_UPDATE_MS)
        return;

    read_tick = now;
    have_reading = ON;
    mv = POWER_GetBatVoltage();
    DSO_DrawBatteryValue(mv, ON);
}

static void DSO_DrawBars(void)
{
    uint8_t i;
    static const char *labels[] = {"V/DIV", "T/DIV", "Vpp", "Freq"};

    /* Top status bar */
    LCD_FillRect(0, 0, DSO_SCREEN_W, DSO_TOPBAR_H, DSO_PANEL_COLOR);
    LCD_HLine(0, DSO_TOPBAR_H - 1, DSO_SCREEN_W, DSO_PANEL_BORDER);

    /* Bottom readout bar */
    LCD_FillRect(0, DSO_BOTTOM_BAR_Y, DSO_SCREEN_W, DSO_BOTTOM_BAR_H,
                 DSO_PANEL_COLOR);
    LCD_HLine(0, DSO_BOTTOM_BAR_Y, DSO_SCREEN_W, DSO_PANEL_BORDER);

    for(i = 1; i < 4; i++){
        LCD_VLine(i * DSO_READOUT_CELL_W, DSO_BOTTOM_BAR_Y + 4,
                  DSO_BOTTOM_BAR_H - 8, DSO_PANEL_BORDER);
    }

    LIB2D_SetColors(DSO_TEXT_DIM_COLOR, DSO_PANEL_COLOR);
    for(i = 0; i < 4; i++){
        LIB2D_Text(i * DSO_READOUT_CELL_W + DSO_READOUT_PAD_X,
                   DSO_READOUT_LABEL_Y, labels[i]);
    }

    /* Measurement placeholders until the first capture is processed */
    DSO_ReadoutBegin(2, DSO_TEXT_DIM_COLOR);
    LIB2D_Print("---");
    DSO_ReadoutBegin(3, DSO_TEXT_DIM_COLOR);
    LIB2D_Print("---");

    /* Battery voltage readout in the top bar */
    DSO_DrawBatteryValue(0, OFF);

    /* Trigger edge label in the top bar */
    LIB2D_SetColors(DSO_TEXT_DIM_COLOR, DSO_PANEL_COLOR);
    LIB2D_Text(DSO_TGLABEL_X, DSO_TGLABEL_Y, "TRIG");
}

uint16_t DSO_ChannelUpdateVscale(Channel *ch){
uint16_t scale = vscales[ch->scaleidx];

    DSO_ReadoutBegin(0, ch->color);

    if(scale < VS_1V){
        LIB2D_Print("%umV",scale);
    }else if((scale % VS_1V) == 0){
        LIB2D_Print("%uV", scale / VS_1V);
    }else{
        uint32_t tenths = (scale + (VS_1V / 20)) / (VS_1V / 10);
        LIB2D_Print("%u.%uV", tenths / 10, tenths % 10);
    }
    return scale;
}

uint8_t DSO_ChannelVscale(void *data){
uint16_t index;
    dso.channel = *((uint8_t*)data);
    index = dso.channels[dso.channel].scaleidx;
    if(BUTTON_GetEvents() == BUTTON_PRESSED){
        switch(BUTTON_GetValue()){
            case BUTTON_RIGHT:
                if( index < (sizeof(vscales)/sizeof(uint16_t))-1)
                    index++;
                break;

            case BUTTON_LEFT:
                if(index > 0)
                    index--;
                break;

            case BUTTON_A:
                return ON;

            default:
                break;
        }
        dso.channels[dso.channel].scaleidx = index;
        DSO_ChannelUpdateVscale(&dso.channels[dso.channel]);
        CONTROL_SetGain(dso.channels[dso.channel].scaleidx);

    }
    return OFF;
}

void DSO_DrawMenuItem(Menu *dm, uint8_t item, uint8_t selected){
    uint16_t x = dm->x + DSO_GRID_ORIGIN_X;
    uint16_t y = dm->y + DSO_GRID_ORIGIN_Y;
    uint16_t row_x = x + 2;
    uint16_t row_y = y + DSO_MENU_LIST_Y + (item * DSO_MENU_ITEM_H);
    uint16_t row_w = dm->w - 4;

    if(selected){
        LCD_FillRect(row_x, row_y, row_w, DSO_MENU_ITEM_H - 1, dm->sbcolor);
        LCD_FillRect(row_x, row_y, 2, DSO_MENU_ITEM_H - 1, DSO_ACCENT_COLOR);
        LIB2D_SetColors(dm->sfcolor, dm->sbcolor);
    }else{
        LCD_FillRect(row_x, row_y, row_w, DSO_MENU_ITEM_H - 1, dm->bcolor);
        LIB2D_SetColors(dm->fcolor, dm->bcolor);
    }

    LIB2D_Text(row_x + DSO_MENU_LEFT_PADDING, row_y + 2,
               dm->items[item].name);
}

static void DSO_DrawMenuPanel(Menu *dm)
{
    uint16_t i;
    uint16_t x = dm->x + DSO_GRID_ORIGIN_X;
    uint16_t y = dm->y + DSO_GRID_ORIGIN_Y;
    uint16_t list_end = DSO_MENU_LIST_Y + dm->nitems * DSO_MENU_ITEM_H;

    LCD_FillRect(x, y, dm->w, dm->h, dm->bcolor);
    LCD_Rect(x, y, dm->w - 1, dm->h - 1, DSO_MENU_BORDER);

    LIB2D_SetColors(DSO_ACCENT_COLOR, dm->bcolor);
    LIB2D_Text(x + DSO_MENU_LEFT_PADDING, y + 5,
               dm->title ? dm->title : "MENU");

    LCD_HLine(x + 6, y + 16, dm->w - 12, DSO_MENU_BORDER);

    for(i = 0; i < dm->nitems; i++){
        DSO_DrawMenuItem(dm, i, i == dm->select ? ON : OFF);
    }

    LCD_HLine(x + 6, y + list_end, dm->w - 12, DSO_MENU_BORDER);
    LIB2D_SetColors(DSO_TEXT_DIM_COLOR, dm->bcolor);
    LIB2D_Text(x + 8, y + list_end + 5, "<> SEL A:OK");
}

uint8_t DSO_ShowMenu(Menu *dm){
    if(!dm->visible){
        DSO_DrawMenuPanel(dm);
        dm->visible = ON;
    }

    if(BUTTON_GetEvents() == BUTTON_PRESSED){
        switch(BUTTON_GetValue()){
            case BUTTON_LEFT:
                if(dm->select > 0){
                    DSO_DrawMenuItem(dm, dm->select, OFF);
                    dm->select--;
                    DSO_DrawMenuItem(dm, dm->select, ON);
                }
                break;

            case BUTTON_RIGHT:
                if(dm->select < (int8_t)dm->nitems - 1){
                    DSO_DrawMenuItem(dm, dm->select, OFF);
                    dm->select++;
                    DSO_DrawMenuItem(dm, dm->select, ON);
                }
                break;

            case BUTTON_A:
                dm->visible = OFF;
                return ON;

            default:
                break;
        }
    }

    return OFF;
}

void DSO_HideMenu(Menu *dm){
uint16_t i;
    for(i = dm->x; i < dm->x + dm->w; i++){
        if(i < DSO_GRID_W)
            DSO_RestoreWaveColumn(i);
    }
    dm->visible = OFF;
}

uint16_t DSO_DrawTimeBase(Dso *ds){
uint16_t timebase = tbases[ds->timebase];

    DSO_ReadoutBegin(1, DSO_ACCENT_COLOR);

    if(timebase < TB_1MS){
        LIB2D_Print("%uus", timebase);
    }else if((timebase % TB_1MS) == 0){
        LIB2D_Print("%ums", timebase / TB_1MS);
    }else{
        uint32_t tenths = (timebase + 50) / 100;
        LIB2D_Print("%u.%ums", tenths / 10, tenths % 10);
    }
    return timebase;
}


uint8_t DSO_SelectHpos(void *data){
    (void)data;
    if(BUTTON_GetEvents() == BUTTON_PRESSED || BUTTON_GetEvents() == BUTTON_HOLD){
            switch(BUTTON_GetValue()){
                case BUTTON_LEFT:
                    DSO_MoveHpos(-1);
                    break;

                case BUTTON_RIGHT:
                    DSO_MoveHpos(1);
                    break;

                case BUTTON_LEFT | BUTTON_LEFT2:
                    DSO_MoveHpos(-4);
                    break;

                case BUTTON_RIGHT | BUTTON_RIGHT2:
                    DSO_MoveHpos(4);
                    break;
                case BUTTON_A:
                    return ON;
                default:
                    break;
                }
        }
        return OFF;
}

uint8_t DSO_SelectTbase(void *data){
    (void)data;
    if(BUTTON_GetEvents() == BUTTON_PRESSED){
        switch(BUTTON_GetValue()){
            case BUTTON_RIGHT:
                if(dso.timebase < (sizeof(tbases)/sizeof(uint16_t))-1)
                    dso.timebase++;
                break;

            case BUTTON_LEFT:
                if( dso.timebase > 0 )
                    dso.timebase--;
                break;

            case BUTTON_A:
                return ON;

            default:
                break;;
            }
            CAP_SetSampleRate(DSO_DrawTimeBase(&dso) / DSO_SAMPLES_PER_DIVISION);
    }
    return OFF;
}

void DSO_TriggerCursor(Trigger *tg){
int8_t i;
    for(i = DSO_CURSOR_W - 1; i >= 0 ; --i){
        LCD_FillRect(
            (DSO_GRID_ORIGIN_X + DSO_GRID_W ) + DSO_CURSOR_W - i,     // cursor is drawn one pixel after grid
            DSO_CURSOR_ORIGIN + tg->pos + i,                          // Cursor center + offset
            1,                                                        // 1 pixel line
            DSO_CURSOR_H - (i * 2),                                   // each line is bigger by 2 px
            tg->color);
    }
}

uint8_t DSO_TriggerLevel(void *data){
    int8_t step = 0;
    int16_t oldpos, newpos;
    uint16_t x;
    (void)data;

    if(BUTTON_GetEvents() != BUTTON_PRESSED && BUTTON_GetEvents() != BUTTON_HOLD)
        return OFF;

    switch(BUTTON_GetValue()){
        case BUTTON_LEFT:
            step = -1;
            break;

        case BUTTON_RIGHT:
            step = 1;
            break;

        case BUTTON_LEFT | BUTTON_LEFT2:
            step = -4;
            break;

        case BUTTON_RIGHT | BUTTON_RIGHT2:
            step = 4;
            break;

        case BUTTON_A:
            return ON;

        default:
            return OFF;
    }

    oldpos = dso.trigger.pos;
    newpos = oldpos + step;
    if(newpos < -(DSO_GRID_H / 2))
        newpos = -(DSO_GRID_H / 2);
    if(newpos > (DSO_GRID_H / 2))
        newpos = (DSO_GRID_H / 2);
    if(newpos == oldpos)
        return OFF;

    /* Erase old dashed line and right-edge cursor */
    DSO_DrawTriggerRow(oldpos, OFF);
    LCD_FillRect(DSO_GRID_ORIGIN_X + DSO_GRID_W + 1,
                 DSO_CURSOR_ORIGIN + oldpos,
                 DSO_CURSOR_W, DSO_CURSOR_H, DSO_BACKGROUND);

    dso.trigger.pos = newpos;

    /* Draw new dashed line and cursor, then restore trace pixels that
     * crossed either the old or the new trigger level. */
    DSO_DrawTriggerRow(newpos, ON);
    DSO_TriggerCursor(&dso.trigger);
    CONTROL_SetTriggerLevel(dso.trigger.pos);

    if(screenwave_valid){
        for(x = 0; x < DSO_GRID_W; x++){
            int16_t a = screenwave[x];
            int16_t b = screenwave[x + 1];
            int16_t lo = (a < b) ? a : b;
            int16_t hi = (a < b) ? b : a;

            if((lo <= oldpos && oldpos <= hi) ||
               (lo <= newpos && newpos <= hi))
                DSO_RestoreWaveSpan(x);
        }
    }
    return OFF;
}

/*
 * @brief this function changes trigger mode and change the current control to
 * time base changing, check if this feature is useful
 */
uint8_t DSO_TriggerMode(void *data){
    dso.trigger.mode = *((uint8_t*)data);
    if(dso.trigger.mode == TRIGGER_SINGLE){
        dso.state = DSO_READY;
        CAP_Stop();
        CAP_Start(dso.channels[DSO_SIGNAL0_CHANNEL].buffer, DSO_MAX_SAMPLES);
        DSO_TriggerStatus(TRIGGER_READY);
    }else{
        dso.state = DSO_RUN;
        DSO_TriggerStatus(dso.trigger.mode);
    }
    dso.activeControl = DSO_SelectTbase;
    return OFF;
}

uint8_t DSO_TriggerEdge(void *data){
    const TriggerIcon *icon = (const TriggerIcon*)data;
    uint8_t i, j, r;
    uint16_t *start = DSO_NextVSlice();
    uint16_t *pdata = start;

    dso.trigger.edge = icon->edge;

    LCD_FillRect(DSO_TGEDGE_DRO_X - 1, DSO_TGEDGE_DRO_Y - 1,
                 icon->w + 2, icon->h + 2, DSO_PANEL_COLOR);

    for(j = 0; j < icon->h; j++){
        r = icon->rows[j];
        for(i = 0; i < icon->w ; i++){
            *pdata++ = (r & (0x80 >> i)) ? DSO_TG_EDGE_COLOR : DSO_PANEL_COLOR;
        }
    }

    LCD_WriteArea(DSO_TGEDGE_DRO_X, DSO_TGEDGE_DRO_Y, icon->w, icon->h, start);

    CAP_SetTriggerEdge(dso.trigger.edge == TRIGGER_RISING_EDGE);
    dso.activeControl = DSO_SelectTbase;
    return OFF;
}

void DSO_TriggerStatus(uint8_t tgs){
    const char *st;
    uint16_t color;

    switch(tgs & (TRIGGER_STATUS_MASK | TRIGGER_MODE_MASK)){
        case TRIGGER_STOP:
            st = "STOP";
            color = DSO_ERROR_COLOR;
            break;
        case TRIGGER_READY:
            st = "READY";
            color = DSO_WARN_COLOR;
            break;
        case TRIGGER_AUTO:
            st = "AUTO";
            color = DSO_GOOD_COLOR;
            break;
        case TRIGGER_NORMAL:
            st = "NORM";
            color = DSO_ACCENT_COLOR;
            break;
        case TRIGGER_SINGLE:
            st = "SINGLE";
            color = DSO_ACCENT_COLOR;
            break;

        default:
            return;
    }

    LCD_FillRect(DSO_TGSTATUS_X, DSO_TGSTATUS_Y - 1,
                 DSO_TGSTATUS_W, DSO_TGSTATUS_H + 2, DSO_PANEL_COLOR);
    LCD_FillRect(DSO_TGSTATUS_X, DSO_TGSTATUS_Y - 1,
                 3, DSO_TGSTATUS_H + 2, color);
    LIB2D_SetColors(color, DSO_PANEL_COLOR);
    LIB2D_Text(DSO_TGSTATUS_TEXT_X, DSO_TGSTATUS_Y, st);
}

void DSO_TriggerInfo(Trigger *tg){
    (void)tg;
    //TODO Add info on trigger level and edge
}


uint8_t DSO_MenuSelector(void *data){
Menuentry *entry;
    if(DSO_ShowMenu((Menu*)data)){
        DSO_HideMenu((Menu*)data);
        entry = &((Menu*)data)->items[((Menu*)data)->select];
        dso.activeControl = entry->function;
        dso.menudata = entry->data;
    }
    return OFF;
}

static inline int16_t DSO_SampleToY(int16_t value)
{
    int16_t y = map(value + DSO_ZERO_CAL, 0, DSO_SAMPLE_MAX_VALUE,
                    DSO_GRID_H / 2, -(DSO_GRID_H / 2));

    if(y > DSO_GRID_H / 2)
        y = DSO_GRID_H / 2;
    if(y < -(DSO_GRID_H / 2))
        y = -(DSO_GRID_H / 2);
    return y;
}

static void DSO_DrawWaveColumn(uint16_t x, int16_t old1, int16_t old2,
                               int16_t new1, int16_t new2, uint16_t color)
{
    int16_t nlo = (new1 < new2) ? new1 : new2;
    int16_t nhi = (new1 < new2) ? new2 : new1;
    int16_t olo = (old1 < old2) ? old1 : old2;
    int16_t ohi = (old1 < old2) ? old2 : old1;
    int16_t lo = (olo < nlo) ? olo : nlo;
    int16_t hi = (ohi > nhi) ? ohi : nhi;

    if(!screenwave_valid){
        lo = nlo;
        hi = nhi;
    }
    DSO_DrawColumn(x, lo, hi, nlo, nhi, color);
}

#if DSO_ENABLE_MEASUREMENTS
static uint8_t meas_shown;
static uint8_t meas_shown_valid;
static uint32_t meas_shown_vpp;
static uint32_t meas_shown_freq;

static void DSO_DrawMeasurements(const MeasureResult *m){
    uint32_t vpp = m->vpp_mv;
    uint32_t freq = m->freq_hz;

    if(meas_shown && meas_shown_valid == m->valid &&
       meas_shown_vpp == vpp && meas_shown_freq == freq)
        return;

    meas_shown = 1;
    meas_shown_valid = m->valid;
    meas_shown_vpp = vpp;
    meas_shown_freq = freq;

    if(!m->valid){
        DSO_ReadoutBegin(2, DSO_TEXT_DIM_COLOR);
        LIB2D_Print("---");
        DSO_ReadoutBegin(3, DSO_TEXT_DIM_COLOR);
        LIB2D_Print("---");
        return;
    }

    DSO_ReadoutBegin(2, DSO_TEXT_COLOR);
    if(vpp < 1000){
        LIB2D_Print("%umV", vpp);
    }else{
        LIB2D_Print("%u.%02uV", vpp / 1000, (vpp % 1000) / 10);
    }

    DSO_ReadoutBegin(3, DSO_TEXT_COLOR);
    if(freq == 0){
        LIB2D_Print("---");
    }else if(freq < 1000){
        LIB2D_Print("%uHz", freq);
    }else if(freq < 1000000){
        LIB2D_Print("%u.%02ukHz", freq / 1000, (freq % 1000) / 10);
    }else{
        LIB2D_Print("%u.%02uMHz", freq / 1000000, (freq % 1000000) / 10000);
    }
}
#endif

void DSO_DrawWaves(void){
uint32_t i;
int32_t sidx;
Channel *ch = &dso.channels[DSO_SIGNAL0_CHANNEL];
int16_t last_p2 = 0;

    if(DSO_MenuVisible())
        return;

#if DSO_DEBUG_OVERLAY
    UTIL_StartTiming();
#endif
    sidx = CAP_GetTriggerOffset();

    if(sidx > 0){
        // Place the trigger sample at the centre of the screen
        sidx -= DSO_GRID_W / 2;
    }else{
        // No trigger: show the middle of the capture buffer
        sidx = (DSO_MAX_SAMPLES / 2) - (DSO_GRID_W / 2);
    }

    sidx += dso.hpos;

    for(i = 0; i < DSO_GRID_W; i++, sidx++){
        uint32_t si = (uint32_t)sidx & (DSO_MAX_SAMPLES - 1);
        uint32_t ni = (si + 1) & (DSO_MAX_SAMPLES - 1);
        int16_t p1 = DSO_SampleToY(ch->buffer[si]);
        int16_t p2 = DSO_SampleToY(ch->buffer[ni]);

        DSO_DrawWaveColumn(i, screenwave[i], screenwave[i + 1],
                           p1, p2, ch->color);
        screenwave[i] = p1;
        last_p2 = p2;
    }
    screenwave[DSO_GRID_W] = last_p2;
    screenwave_valid = ON;

#if DSO_ENABLE_MEASUREMENTS
    {
        static uint32_t next_meas_tick;
        uint8_t update = ON;

        if(dso.trigger.mode == TRIGGER_AUTO){
            uint32_t now = GetTick();
            if((int32_t)(now - next_meas_tick) < 0){
                update = OFF;
            }else{
                next_meas_tick = now + 200;
            }
        }
        if(update){
            MEAS_Compute(dso.channels[DSO_SIGNAL0_CHANNEL].buffer, DSO_MAX_SAMPLES,
                         tbases[dso.timebase] / DSO_SAMPLES_PER_DIVISION,
                         vscales[dso.channels[DSO_SIGNAL0_CHANNEL].scaleidx],
                         &measurement);
            DSO_DrawMeasurements(&measurement);
        }
    }
#endif

#if DSO_DEBUG_OVERLAY
    UTIL_StopTiming();
    UTIL_wps();
#endif
}

static void DSO_DrawCentered(uint16_t y, const char *s,
                             uint16_t color, uint16_t bg)
{
    uint16_t w = (uint16_t)strlen(s) * LIB2D_GetFontWidth();
    uint16_t x = (DSO_SCREEN_W > w) ? (DSO_SCREEN_W - w) / 2 : 0;

    LIB2D_SetColors(color, bg);
    LIB2D_Text(x, y, s);
}

void DSO_SystemInfo(void){
    LCD_Clear(DSO_BACKGROUND);

    LCD_FillRect(0, 0, DSO_SCREEN_W, 3, DSO_ACCENT_COLOR);

    LIB2D_SetAttribute(FONT_DOUBLE);
    LIB2D_SetColors(DSO_ACCENT_COLOR, DSO_BACKGROUND);
    LIB2D_Text((DSO_SCREEN_W - (4 * 16)) / 2, 66, "TDSO");
    LIB2D_SetAttribute(FONT_NORMAL);

    DSO_DrawCentered(98, "OSCILLOSCOPE", DSO_TEXT_COLOR, DSO_BACKGROUND);
    LCD_HLine(96, 114, 128, DSO_PANEL_BORDER);
    DSO_DrawCentered(128, "STM32F103  -  1 Msps",
                     DSO_TEXT_DIM_COLOR, DSO_BACKGROUND);
    DSO_DrawCentered(148, "320x240 TFT",
                     DSO_TEXT_DIM_COLOR, DSO_BACKGROUND);
    DSO_DrawCentered(212, "Version " DSO_VERSION,
                     DSO_TEXT_DIM_COLOR, DSO_BACKGROUND);

    LCD_Bkl(ON);
    DelayMs(1500);
    LCD_Bkl(OFF);
}

void DSO_Init(void){

    /* Calibrate the ADC against VREFINT before the sample engine takes over
     * ADC1. This also gives POWER_GetBatVoltage() its mV/count scale. */
    POWER_CalibrateADC();

	DSO_SystemInfo();

    LCD_Clear(DSO_BACKGROUND);

    dso.hpos = 0;
    dso.timebase = TB_1MS_IDX - 3;
    dso.channel = DSO_SIGNAL0_CHANNEL;

    dso.trigger.index = (DSO_GRID_W / 2);
    dso.trigger.color = DSO_TRIGGER_COLOR;
    dso.trigger.mode = TRIGGER_AUTO;
    dso.trigger.edge = TRIGGER_RISING_EDGE;
    dso.trigger.pos = 0;
    dso.state = DSO_RUN;

    dso.channels[DSO_SIGNAL0_CHANNEL].pos = 0;
    dso.channels[DSO_SIGNAL0_CHANNEL].scaleidx = VS_1V_IDX;
    dso.channels[DSO_SIGNAL0_CHANNEL].color = DSO_TRACE_COLOR;
    dso.channels[DSO_SIGNAL0_CHANNEL].active = ON;
    dso.channels[DSO_SIGNAL0_CHANNEL].buffer = samples;

    memset(screenwave, 0, sizeof(screenwave));
    screenwave_valid = OFF;

    DSO_DrawBars();
    DSO_ClearGrid();

    DSO_DrawHpos(DSO_HPOS_W / 2);
    DSO_DrawTimeBase(&dso);

    DSO_TriggerCursor(&dso.trigger);
    DSO_TriggerStatus(dso.trigger.mode);
    DSO_TriggerEdge((void*)&tg_rising_icon);

    DSO_ChannelUpdateVscale(&dso.channels[DSO_SIGNAL0_CHANNEL]);

    CONTROL_Init(&dso);

    DSO_ChannelUpdateVpos(&dso, DSO_SIGNAL0_CHANNEL, DSO_MAX_CHANNELS);

    dso.activeControl = DSO_SelectTbase;
    dso.menudata = NULL;

    CONTROL_TestSignal(ON);

    LCD_Bkl(ON);

    CAP_Init();
    CAP_SetSampleRate(tbases[dso.timebase] / DSO_SAMPLES_PER_DIVISION);
}

void DSO_Run(uint8_t doloop){
uint32_t ticks;
uint8_t rearm;
static uint32_t led_off_tick;
	do{
      ticks = GetTick();
		switch(dso.trigger.mode){
			case TRIGGER_AUTO:              // display signal even if trigger not present
                if(CAP_IsEnded()){
                   DSO_DrawWaves();
                   if( CAP_Triggered()){
                	   LED_ON;
                	   led_off_tick = GetTick() + 10;
                   }
                   CAP_Start(dso.channels[DSO_SIGNAL0_CHANNEL].buffer, DSO_MAX_SAMPLES );
                }
                break;

			case TRIGGER_NORMAL:            // only update wave if signal reach trigger level
			    if(CAP_IsEnded()){
			        if(CAP_Triggered()){
			            DSO_DrawWaves();
			        }
			        CAP_Start(dso.channels[DSO_SIGNAL0_CHANNEL].buffer, DSO_MAX_SAMPLES );
			    }
			    break;

			case TRIGGER_SINGLE:
			    if(CAP_IsEnded()){
			        if(CAP_Triggered()){
			            if(dso.state != DSO_STOP && !DSO_MenuVisible()){
			                DSO_DrawWaves();
			                dso.state = DSO_STOP;
			                DSO_TriggerStatus(TRIGGER_STOP);
			            }
			        }else if(dso.state == DSO_READY){
			            // Capture completed without a trigger: keep waiting
			            CAP_Start(dso.channels[DSO_SIGNAL0_CHANNEL].buffer, DSO_MAX_SAMPLES);
			            DSO_TriggerStatus(TRIGGER_READY);
			        }
			    }
				break;

			default: break;
		}

		if(POWER_EnterStandby()){
			LCD_Clear(LCD_BLACK);
			LIB2D_SetColors(LCD_WHITE, LCD_BLACK);
		    LIB2D_Text(20,20, "Shuting Down!");
		    DelayMs(2000);
		    POWER_PowerOff();
		}

		BUTTON_Read();
        DSO_UpdateBattery();

		// Re-arm with LEFT/RIGHT after a triggered single capture. Consume the
		// key press so it does not also change the timebase.
		rearm = 0;
		if(dso.trigger.mode == TRIGGER_SINGLE && dso.state == DSO_STOP &&
		   dso.activeControl == DSO_SelectTbase &&
		   BUTTON_GetEvents() == BUTTON_PRESSED &&
		   (BUTTON_GetValue() == BUTTON_LEFT || BUTTON_GetValue() == BUTTON_RIGHT)){
			dso.state = DSO_READY;
			CAP_Start(dso.channels[DSO_SIGNAL0_CHANNEL].buffer, DSO_MAX_SAMPLES);
			DSO_TriggerStatus(TRIGGER_READY);
			rearm = 1;
		}

		if(!rearm && dso.activeControl(dso.menudata)){
			//mainmenu.select = 0;
			dso.activeControl = DSO_MenuSelector;
			dso.menudata = &mainmenu;
		}

		if(led_off_tick && (int32_t)(GetTick() - led_off_tick) >= 0){
			LED_OFF;
			led_off_tick = 0;
		}

		ticks = ElapsedTicks(ticks) / 1000;  // convert to ms
		if(ticks < 20)                       // 50Hz refresh
		    DelayMs(20 - ticks);

	}while(doloop);
}

