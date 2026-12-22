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
static uint16_t vslice[DSO_GRID_H];
#if DSO_ENABLE_MEASUREMENTS
static MeasureResult measurement;
#endif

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
  .x = 208,
  .y = 5,
  .w = 85,
  .h = sizeof(tmenu)/sizeof(Menuentry) * DSO_MENU_ITEM_SPACING,
  .items = tmenu,
  .nitems = sizeof(tmenu)/sizeof(Menuentry),
  .fcolor = LCD_WHITE,
  .bcolor = DSO_TRIGGER_MENU_BG,
  .sfcolor = LCD_WHITE,
  .sbcolor = DSO_TRIGGER_MENU_FG,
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
  .x = 208,
  .y = 5,
  .w = 85,
  .h = sizeof(fmenu)/sizeof(Menuentry) * DSO_MENU_ITEM_SPACING,
  .items = fmenu,
  .nitems = sizeof(fmenu)/sizeof(Menuentry),
  .fcolor = LCD_WHITE,
  .bcolor = DSO_TRIGGER_MENU_BG,
  .sfcolor = LCD_WHITE,
  .sbcolor = DSO_TRIGGER_MENU_FG,
  .select = 0,
  .visible = OFF
};

/*
 * @brief move through samples
 * @param distance to move, range -52:52
 */
void DSO_MoveHpos(int8_t dist){
int16_t newpos = dso.hpos + dist;
uint8_t dx;

    if(newpos < -((DSO_HPOS_W/2)-(DSO_HPOS_BOX_W/2)) || newpos > ((DSO_HPOS_W/2)-(DSO_HPOS_BOX_W/2)))
        return;

    dx = (dist < 0 ) ? -dist : dist;

    // Redraw hposition top box
    if(newpos >= dso.hpos ){
        LCD_FillRect(DSO_HPOS_BOX_ORIGIN + dso.hpos, DSO_HPOS_ORIGIN_Y, dx ,DSO_HPOS_H, DSO_BACKGROUND);
        LCD_Line(DSO_HPOS_BOX_ORIGIN + dso.hpos+dx, DSO_HPOS_ORIGIN_Y + (DSO_HPOS_H/2), DSO_HPOS_BOX_ORIGIN + dso.hpos, DSO_HPOS_ORIGIN_Y + (DSO_HPOS_H/2), DSO_HPOS_COLOR);
    }
    else{
        LCD_FillRect(DSO_HPOS_BOX_ORIGIN + dso.hpos + DSO_HPOS_BOX_W - dx , DSO_HPOS_ORIGIN_Y, dx ,DSO_HPOS_H, DSO_BACKGROUND);
        LCD_Line(DSO_HPOS_BOX_ORIGIN + DSO_HPOS_BOX_W + dso.hpos, DSO_HPOS_ORIGIN_Y + (DSO_HPOS_H/2), DSO_HPOS_BOX_ORIGIN + DSO_HPOS_BOX_W + dso.hpos - dx, DSO_HPOS_ORIGIN_Y + (DSO_HPOS_H/2), DSO_HPOS_COLOR);
    }

    dso.hpos = newpos;
    LCD_FillRect(DSO_HPOS_BOX_ORIGIN + dso.hpos, DSO_HPOS_ORIGIN_Y, DSO_HPOS_BOX_W, DSO_HPOS_H, DSO_HPOS_BOX_COLOR);
    //printf("%u (%d)\n",(uint16_t)dso.hpos, dso.hpos);
}

/**
 * @brief grid stuff
 **/
void DSO_DrawHpos(uint8_t hp){
    (void)hp;
    LCD_Line(DSO_HPOS_ORIGIN_X-1-(DSO_HPOS_W/2), DSO_HPOS_ORIGIN_Y + (DSO_HPOS_H/2), DSO_HPOS_ORIGIN_X + (DSO_HPOS_W/2), DSO_HPOS_ORIGIN_Y + (DSO_HPOS_H/2), DSO_HPOS_COLOR);
    LCD_Line(DSO_HPOS_ORIGIN_X-1-(DSO_HPOS_W/2), DSO_HPOS_ORIGIN_Y-1, DSO_HPOS_ORIGIN_X-1-(DSO_HPOS_W/2) , DSO_HPOS_ORIGIN_Y-1 + DSO_HPOS_H, DSO_HPOS_COLOR);
    LCD_Line(DSO_HPOS_ORIGIN_X+1+(DSO_HPOS_W/2), DSO_HPOS_ORIGIN_Y-1, DSO_HPOS_ORIGIN_X+1+ (DSO_HPOS_W/2) , DSO_HPOS_ORIGIN_Y - 1 + DSO_HPOS_H, DSO_HPOS_COLOR);
    DSO_MoveHpos(0);
}


 /**
  *
  **/
void DSO_DrawGridSlice(int16_t y1, int16_t y2, uint16_t x){
    uint16_t dy;
    uint16_t *pvslice = vslice;
    int16_t sy, lo, hi;

    lo = (y1 < y2) ? y1 : y2;
    hi = (y1 < y2) ? y2 : y1;

    // clip to window; keep at least a one pixel slice for erasing old trace
    if(hi < -(DSO_GRID_H/2))
        lo = hi = -(DSO_GRID_H/2);
    if(lo >  (DSO_GRID_H/2))
        lo = hi =  (DSO_GRID_H/2);
    if(lo < -(DSO_GRID_H/2))
        lo = -(DSO_GRID_H/2);
    if(hi >  (DSO_GRID_H/2))
        hi =  (DSO_GRID_H/2);

    dy = (uint16_t)(hi - lo + 1);
    y1 = lo;
    sy = lo;

    if( ((x % (DSO_GRID_W / DSO_GRID_H_DIVISIONS)) == 0) ||
            x == ((DSO_GRID_W /2) - 1) || x == ((DSO_GRID_W /2) + 1)){
        //vertical grid rule
        while(y1 <= hi ){
            if(((y1 % DSO_GRID_DOT_SPACE) == 0) ||
                ( ((y1 == -1) || (y1 == 1)) && (x != ((DSO_GRID_W/2) -1)) && (x != ((DSO_GRID_W/2)) +1) )){
				*pvslice = DSO_GRID_COLOR;
            }else{
                *pvslice = LCD_BLACK;
            }
            y1++;
            pvslice++;
        }
    }else if((x % DSO_GRID_DOT_SPACE) == 0){
        //horizontal grid rule
        while(y1 <= hi ){
            if(((y1 % (DSO_GRID_H / DSO_GRID_V_DIVISIONS)) == 0) ||
                    (y1 == -1) || (y1 == 1)){
                *pvslice = DSO_GRID_COLOR;
            }else{
                *pvslice = LCD_BLACK;
            }
            y1++;
            pvslice++;
        }
    }else{
        // no grid rule
        while(y1 <= hi){
            *pvslice = LCD_BLACK;
            y1++;
            pvslice++;
        }
    }

    LCD_WriteArea(x + DSO_GRID_ORIGIN_X, sy + DSO_GRID_CENTER, 1, dy, vslice);
}

void DSO_DrawGridHline(uint16_t y){
uint16_t i;
    y += DSO_GRID_ORIGIN_Y;
    for(i=0; i < DSO_GRID_W; i+= DSO_GRID_DOT_SPACE){
        LCD_Pixel(DSO_GRID_ORIGIN_X + i, y, DSO_GRID_COLOR);
    }
}

void DSO_DrawGridVline(uint16_t x){
uint16_t i;
    x += DSO_GRID_ORIGIN_X;
    for(i=0; i < DSO_GRID_H; i+= DSO_GRID_DOT_SPACE){
        LCD_Pixel(x,DSO_GRID_ORIGIN_Y + i, DSO_GRID_COLOR);
    }
}

void DSO_DrawGrid(void){
uint16_t i;
uint8_t hspace = DSO_GRID_W / DSO_GRID_H_DIVISIONS, vspace = DSO_GRID_H / DSO_GRID_V_DIVISIONS;

    for(i=hspace; i < DSO_GRID_W; i+=hspace ){      //vertical dots
        DSO_DrawGridVline(i);
    }

    for(i=vspace; i < DSO_GRID_H; i+=vspace ){      // Horizontal dots
        DSO_DrawGridHline(i);
    }

    DSO_DrawGridVline((DSO_GRID_W/2) - 1);          //Y axis Highlight
    DSO_DrawGridVline((DSO_GRID_W/2) + 1);

    DSO_DrawGridHline((DSO_GRID_H/2) - 1);          //X axis Highlight
    DSO_DrawGridHline((DSO_GRID_H/2) + 1);

    LCD_Rect(DSO_GRID_ORIGIN_X - 1, DSO_GRID_ORIGIN_Y - 1, DSO_GRID_W + 1, DSO_GRID_H + 1, DSO_GRID_FRAME_COLOR);    //Outside frame
}

void DSO_ClearGrid(void)
{
    LCD_FillRect(DSO_GRID_ORIGIN_X, DSO_GRID_ORIGIN_Y, DSO_GRID_W, DSO_GRID_H, LCD_BLACK);
    DSO_DrawGrid();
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

uint16_t DSO_ChannelUpdateVscale(Channel *ch){
uint16_t scale = vscales[ch->scaleidx];

    LIB2D_SetFcolor(DSO_TRACE_COLOR);
    LCD_FillRoundRect(
            DSO_VSCALE_DRO_X,
            DSO_VSCALE_DRO_Y,
            LIB2D_GetFontWidth() * DSO_VSCALE_DRO_W,
            LIB2D_GetFontHeight() + DSO_VSCALE_DRO_H,
            LCD_BLACK);

    LIB2D_SetPos(
    		DSO_VSCALE_DRO_X + LIB2D_GetFontWidth(),
            DSO_VSCALE_DRO_Y + DSO_VSCALE_DRO_H/2);

    LIB2D_SetColors(ch->color, LCD_BLACK);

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
uint16_t x,y;

    x = dm->x + DSO_GRID_ORIGIN_X;
    y = dm->y + DSO_GRID_ORIGIN_Y;

    if( selected ){
        LIB2D_SetFcolor(dm->sfcolor);
        LIB2D_SetBcolor(dm->sbcolor);
        LCD_FillRect(x,
                     y + DSO_MENU_TOP_PADDING - 1 +
                    ((LIB2D_GetFontHeight() + DSO_MENU_TOP_PADDING) * item),
                    dm->w,
                    LIB2D_GetFontHeight() + 2,
                    dm->sbcolor);
    }else{
        LIB2D_SetFcolor(dm->fcolor);
        LIB2D_SetBcolor(dm->bcolor);
        LCD_FillRect(x,
                     y + DSO_MENU_TOP_PADDING -1 +
                    ((LIB2D_GetFontHeight() + DSO_MENU_TOP_PADDING) * item),
                    dm->w,
                    LIB2D_GetFontHeight() + 2,
                    dm->bcolor);
    }

    LIB2D_Text(x + DSO_MENU_LEFT_PADDING,
                 y + DSO_MENU_TOP_PADDING +
                 ((LIB2D_GetFontHeight() +
                 DSO_MENU_TOP_PADDING) * item),
                 dm->items[item].name);
}

uint8_t DSO_ShowMenu(Menu *dm){
int8_t i;

//printf("draw menu %u\n", dm->x);
//LIB2D_SetFont(corrierFont);
    if(!dm->visible){
        //dm->h = dm->nitems * (LIB2D_GetFontHeight() + DSO_MENU_ITEM_SPACING);
        LCD_FillRect(dm->x + DSO_GRID_ORIGIN_X,
                     dm->y + DSO_GRID_ORIGIN_Y,
                     dm->w, dm->h, dm->bcolor);

        for(i=0; i< dm->nitems; i++){
            DSO_DrawMenuItem(dm, i, i == dm->select ? ON : OFF);
        }
        dm->visible = ON;
    }

    if(BUTTON_GetEvents() == BUTTON_PRESSED){
        switch(BUTTON_GetValue()){
            case BUTTON_LEFT:
                DSO_DrawMenuItem(dm, dm->select, OFF);
                if((--dm->select) < 0)
                    dm->select = 0;
                break;

            case BUTTON_RIGHT:
                DSO_DrawMenuItem(dm, dm->select, OFF);
                if((++dm->select) > dm->nitems - 1)
                    dm->select = dm->nitems - 1;
                break;

            case BUTTON_A:
                dm->visible = OFF;
                return ON;

            default:
                return OFF;
        }
        DSO_DrawMenuItem(dm, dm->select, ON);
        LIB2D_SetBcolor(LCD_BLACK);
    }

//LIB2D_SetFont(defaultFont);
    return OFF;
}

void DSO_HideMenu(Menu *dm){
uint16_t i;
    for(i = dm->x; i < dm->x + dm->w; i++)
        DSO_DrawGridSlice(
            -((DSO_GRID_H/2) - dm->y) ,
            -((DSO_GRID_H/2) - dm->y) + dm->h ,
            i);
    dm->visible = OFF;
}

uint16_t DSO_DrawTimeBase(Dso *ds){
uint16_t timebase = tbases[ds->timebase];

    LCD_FillRoundRect(
            DSO_TIMEBASE_DRO_X,
            DSO_TIMEBASE_DRO_Y    ,
            LIB2D_GetFontWidth() * DSO_TIMEBASE_DRO_W,
            LIB2D_GetFontHeight() + DSO_TIMEBASE_DRO_H,
            LCD_BLACK);

    LIB2D_SetPos(
    		DSO_TIMEBASE_DRO_X + LIB2D_GetFontWidth(),
            DSO_TIMEBASE_DRO_Y + DSO_TIMEBASE_DRO_H/2);

    LIB2D_SetColors(DSO_DEFAULT_COLOR, LCD_BLACK);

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
    int16_t newpos;
    (void)data;
    if(BUTTON_GetEvents() == BUTTON_PRESSED || BUTTON_GetEvents() == BUTTON_HOLD){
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


          newpos = dso.trigger.pos + step;

          if(newpos < -((DSO_GRID_H/2)) || newpos > ((DSO_GRID_H/2)))
              return OFF;

          LCD_FillRect(
                      (DSO_GRID_ORIGIN_X + DSO_GRID_W + 1), // erase needs offset of one pixel
                      DSO_CURSOR_ORIGIN + dso.trigger.pos,
                      DSO_CURSOR_W,
                      DSO_CURSOR_H,
                      DSO_BACKGROUND);

          dso.trigger.pos = newpos;
          //dso.trigger.level = DSO_TGOFFSET_LEVEL + newpos;
        DSO_TriggerCursor(&dso.trigger);
        CONTROL_SetTriggerLevel(dso.trigger.pos);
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
    uint16_t *pdata = vslice;

    dso.trigger.edge = icon->edge;

    LCD_FillRoundRect(
            DSO_TGMODE_DRO_X,
            DSO_TGMODE_DRO_Y,
            DSO_TGMODE_DRO_W,
            DSO_TGMODE_DRO_H,
            LCD_BLACK);

    for(j = 0; j < icon->h; j++){
        r = icon->rows[j];
        for(i = 0; i < icon->w ; i++){
            *pdata++ = (r & (0x80 >> i)) ? DSO_TG_EDGE_COLOR : LCD_BLACK;
        }
    }

    LCD_WriteArea(DSO_TGEDGE_DRO_X, DSO_TGEDGE_DRO_Y, icon->w, icon->h, vslice);

    CAP_SetTriggerEdge(dso.trigger.edge == TRIGGER_RISING_EDGE);
    dso.activeControl = DSO_SelectTbase;
    return OFF;
}

void DSO_TriggerStatus(uint8_t tgs){
    char *st;
    (void)tgs;
    LCD_FillRoundRect(
            DSO_TGSWEEP_DRO_X,
            DSO_TGSWEEP_DRO_Y,
            DSO_TGSWEEP_DRO_W,
            DSO_TGSWEEP_DRO_H,
            LCD_BLACK);

    LIB2D_SetFcolor(DSO_TGSWEEP_DRO_COLOR);

    switch(tgs & (TRIGGER_STATUS_MASK | TRIGGER_MODE_MASK)){
        case TRIGGER_STOP:
            LIB2D_SetFcolor(LCD_RED);
            st = "STOP";
            break;
        case TRIGGER_READY:
            st = "READY";
            break;
        case TRIGGER_AUTO:
            st = "AUTO";
            break;
        case TRIGGER_NORMAL:
            st = "NORM";
            break;
        case TRIGGER_SINGLE:
            st = "SINGLE";
            break;

        default:
            return;
    }
    LIB2D_Text(DSO_TGSWEEP_DRO_X + 6, DSO_TGSWEEP_DRO_Y + 2, st);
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

void DSO_DrawSample(Channel *ch, uint16_t sindex, uint16_t x){
    uint16_t nextindex = (sindex + 1) & (DSO_MAX_SAMPLES - 1);
    int16_t p1, p2;

    sindex = sindex & (DSO_MAX_SAMPLES - 1);

    p1 = map(ch->buffer[sindex] + DSO_ZERO_CAL, 0 , DSO_SAMPLE_MAX_VALUE, (DSO_GRID_H/2), -(DSO_GRID_H/2));        // map sample value to display grid
    p2 = map(ch->buffer[nextindex] + DSO_ZERO_CAL, 0 , DSO_SAMPLE_MAX_VALUE, (DSO_GRID_H/2), -(DSO_GRID_H/2));

    p1 = (p1 > (DSO_GRID_H/2)) ? (DSO_GRID_H/2) : p1;     // clip point1 top if off screen
    p1 = (p1 < -(DSO_GRID_H/2)) ? -(DSO_GRID_H/2) : p1;   // clip point bottom if off screen

    screenwave[x] = p1;

    if( p1 == p2){
        LCD_Pixel(x + DSO_GRID_ORIGIN_X, p1 + DSO_GRID_CENTER, ch->color);
    }
    else{
        p2 = (p2 > (DSO_GRID_H/2)) ? (DSO_GRID_H/2) : p2;   // clip point2 top
        p2 = (p2 < -(DSO_GRID_H/2)) ? -(DSO_GRID_H/2) : p2; // clip point2 bottom
        LCD_Line(x + DSO_GRID_ORIGIN_X, DSO_GRID_CENTER + p1,
                 x + DSO_GRID_ORIGIN_X, DSO_GRID_CENTER + p2,
                 ch->color);
    }
}

#if DSO_ENABLE_MEASUREMENTS
static void DSO_DrawMeasurements(const MeasureResult *m){
    uint32_t vpp = m->vpp_mv;
    uint32_t freq = m->freq_hz;

    LCD_FillRect(72, DSO_VSCALE_DRO_Y, 180,
                 LIB2D_GetFontHeight() + DSO_VSCALE_DRO_H, LCD_BLACK);
    LIB2D_SetColors(DSO_DEFAULT_COLOR, LCD_BLACK);
    LIB2D_SetPos(76, DSO_VSCALE_DRO_Y + DSO_VSCALE_DRO_H / 2);

    if(!m->valid){
        LIB2D_Print("---");
        return;
    }

    if(vpp < 1000){
        LIB2D_Print("%umV ", vpp);
    }else{
        LIB2D_Print("%u.%02uV ", vpp / 1000, (vpp % 1000) / 10);
    }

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
        DSO_DrawGridSlice(screenwave[i], screenwave[i + 1], i);
        DSO_DrawSample(&dso.channels[0], sidx, i);
        #ifndef DSO_SINGLE_CHANNEL
        DSO_DrawSample(&dso.channels[1], sidx, i);
        #endif
    }

#if DSO_ENABLE_MEASUREMENTS
    MEAS_Compute(dso.channels[DSO_SIGNAL0_CHANNEL].buffer, DSO_MAX_SAMPLES,
                 tbases[dso.timebase] / DSO_SAMPLES_PER_DIVISION,
                 vscales[dso.channels[DSO_SIGNAL0_CHANNEL].scaleidx],
                 &measurement);
    DSO_DrawMeasurements(&measurement);
#endif

#if DSO_DEBUG_OVERLAY
    UTIL_StopTiming();
    UTIL_wps();
#endif
}

void DSO_SystemInfo(void){
	LIB2D_Print("System Clock: %uMHz\n", SystemCoreClock / 1000000UL);
	LIB2D_Print("Sample Memory: %u bytes\n",
	            (uint32_t)(DSO_MAX_SAMPLES * sizeof(int16_t)));
    LIB2D_Print("Version: %s\n", DSO_VERSION);
#ifdef LCD_USE_ID
	LIB2D_Print("LCD ID: 0x%X\n",LCD_ReadId());
#endif
	LCD_Bkl(ON);
	DelayMs(2000);
    LCD_Bkl(OFF);
}

void DSO_Init(void){

	DSO_SystemInfo();

    LCD_Clear(DSO_BACKGROUND);

    DSO_ClearGrid();

    dso.hpos = 0;
    DSO_DrawHpos(DSO_HPOS_W/2);

    dso.timebase = TB_1MS_IDX - 3;
    DSO_DrawTimeBase(&dso);

    dso.trigger.index = (DSO_GRID_W / 2);
    dso.channel = DSO_SIGNAL0_CHANNEL;

    dso.trigger.color = LCD_ORANGE;
    dso.trigger.mode = TRIGGER_AUTO;
    dso.trigger.edge = TRIGGER_RISING_EDGE;
	dso.trigger.pos = 0;
    dso.state = DSO_RUN;

    DSO_TriggerCursor(&dso.trigger);

    DSO_TriggerStatus(dso.trigger.mode);
    DSO_TriggerEdge((void*)&tg_rising_icon);

    dso.channels[DSO_SIGNAL0_CHANNEL].pos = 0;
    dso.channels[DSO_SIGNAL0_CHANNEL].scaleidx = VS_1V_IDX;
    dso.channels[DSO_SIGNAL0_CHANNEL].color = LCD_YELLOW;
    dso.channels[DSO_SIGNAL0_CHANNEL].active = ON;
    dso.channels[DSO_SIGNAL0_CHANNEL].buffer = samples;      //buffer

#ifndef DSO_SINGLE_CHANNEL
    dso.channels[1].cursor.pos = 0;
    dso.channels[1].cursor.color = BLUE;
    dso.channels[1].cursor.active = ON;
#endif

    DSO_ChannelUpdateVscale(&dso.channels[DSO_SIGNAL0_CHANNEL]);

    CONTROL_Init(&dso);

    DSO_ChannelUpdateVpos(&dso,DSO_SIGNAL0_CHANNEL, DSO_MAX_CHANNELS);

    dso.activeControl = DSO_SelectTbase;
    dso.menudata = NULL;

    memset(screenwave,0,sizeof(screenwave)); // clear old wave storage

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
			            if(dso.state != DSO_STOP){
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

