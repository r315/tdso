#ifndef _dso_h_
#define _dso_h_

#include <inttypes.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DSO_VERSION 			"V1.0"
#define DSO_SCREEN_W            320
#define DSO_SCREEN_H            240

/* Unified dark UI palette */
#define DSO_BACKGROUND			RGB565(8,12,18)
#define DSO_PANEL_COLOR			RGB565(16,22,32)
#define DSO_PANEL_BORDER		RGB565(42,54,72)
#define DSO_TEXT_COLOR			RGB565(236,242,250)
#define DSO_TEXT_DIM_COLOR		RGB565(132,148,168)
#define DSO_ACCENT_COLOR		RGB565(0,196,224)
#define DSO_GOOD_COLOR			RGB565(64,220,130)
#define DSO_WARN_COLOR			RGB565(255,190,60)
#define DSO_ERROR_COLOR			RGB565(255,84,84)

#define DSO_GRID_BG				RGB565(4,7,11)
#define DSO_GRID_COLOR 			RGB565(36,46,60)
#define DSO_GRID_AXIS_COLOR		RGB565(70,88,110)
#define DSO_GRID_FRAME_COLOR 	DSO_PANEL_BORDER
#define DSO_GRID_ORIGIN_X 		12
#define DSO_GRID_ORIGIN_Y 		16
#define DSO_GRID_W 301
#define DSO_GRID_H 201
#define DSO_GRID_H_DIVISIONS 	12
#define DSO_GRID_V_DIVISIONS 	8
#define DSO_GRID_DOT_SPACE 		5
#define DSO_GRID_CENTER 		(DSO_GRID_ORIGIN_Y + (DSO_GRID_H / 2))
#define DSO_SAMPLES_PER_DIVISION (DSO_GRID_W/DSO_GRID_H_DIVISIONS)

/* Top status bar */
#define DSO_TOPBAR_H            16
#define DSO_HPOS_ORIGIN_X 		(DSO_GRID_ORIGIN_X + (DSO_GRID_W/2))
#define DSO_HPOS_ORIGIN_Y 		2
#define DSO_HPOS_W 				128
#define DSO_HPOS_H 				9
#define DSO_HPOS_COLOR 			RGB565(88,104,124)
#define DSO_HPOS_BOX_W 			7
#define DSO_HPOS_BOX_ORIGIN 	(DSO_HPOS_ORIGIN_X - (DSO_HPOS_BOX_W/2))
#define DSO_HPOS_BOX_COLOR 		DSO_ACCENT_COLOR

#define DSO_TGSTATUS_X          4
#define DSO_TGSTATUS_Y          4
#define DSO_TGSTATUS_W          56
#define DSO_TGSTATUS_H          8
#define DSO_TGSTATUS_TEXT_X     (DSO_TGSTATUS_X + 7)

#define DSO_TGLABEL_X           264
#define DSO_TGLABEL_Y           4

/* Battery voltage indicator in the top status bar */
#define DSO_BATTERY_X           230
#define DSO_BATTERY_Y           4
#define DSO_BATTERY_W           32
#define DSO_BATTERY_UPDATE_MS   1000
#define DSO_BATTERY_GOOD_MV     3700
#define DSO_BATTERY_WARN_MV     3400
#define DSO_TGEDGE_DRO_X 		299
#define DSO_TGEDGE_DRO_Y  		2
#define DSO_TG_EDGE_COLOR 		DSO_ACCENT_COLOR

/* Bottom readout bar: four fixed cells */
#define DSO_BOTTOM_BAR_Y        (DSO_GRID_ORIGIN_Y + DSO_GRID_H)
#define DSO_BOTTOM_BAR_H        (DSO_SCREEN_H - DSO_BOTTOM_BAR_Y)
#define DSO_READOUT_CELL_W      80
#define DSO_READOUT_LABEL_Y     (DSO_BOTTOM_BAR_Y + 3)
#define DSO_READOUT_VALUE_Y     (DSO_BOTTOM_BAR_Y + 13)
#define DSO_READOUT_PAD_X       6
#define DSO_READOUT_VALUE_W     (DSO_READOUT_CELL_W - (DSO_READOUT_PAD_X * 2))

/* Menu styling */
#define DSO_MENU_BG             RGB565(18,24,34)
#define DSO_MENU_BORDER         RGB565(52,68,90)
#define DSO_MENU_FG             RGB565(210,220,232)
#define DSO_MENU_SEL_BG         RGB565(0,86,110)
#define DSO_MENU_SEL_FG         LCD_WHITE
#define DSO_MENU_ITEM_H         13
#define DSO_MENU_LIST_Y         20
#define DSO_MENU_CHROME_H       37
#define DSO_MENU_LEFT_PADDING   10
#define DSO_TRIGGER_MENU_BG     DSO_MENU_BG
#define DSO_TRIGGER_MENU_FG     DSO_MENU_SEL_BG

#define DSO_ZERO_CAL            0

#define DSO_TRACE_COLOR 		RGB565(255,214,64)
#define DSO_TRIGGER_COLOR       RGB565(255,142,48)
#define DSO_TRIGGER_LINE_COLOR  RGB565(138,78,32)
#define DSO_DEFAULT_COLOR 		DSO_TEXT_COLOR

#define DSO_MAX_CURSORS 		2
#define DSO_CURSOR_H 			9
#define DSO_CURSOR_W 			5
#define DSO_CURSOR_ORIGIN 		(DSO_GRID_ORIGIN_Y + (DSO_GRID_H/2) - (DSO_CURSOR_H/2))

#define DSO_SINGLE_CHANNEL
#ifdef DSO_SINGLE_CHANNEL
#define DSO_MAX_CHANNELS 		1
#else
#define DSO_MAX_CHANNELS 		3
#endif

#define DSO_SIGNAL0_CHANNEL 	0
#define DSO_TRIGGER_CHANNEL 	1

#define DSO_MAX_SAMPLES 		2048
#define DSO_SAMPLE_MAX_VALUE 	4096

#define TB_1MS 					1000
#define TB_1MS_IDX 				6
#define VS_1V 1000
#define VS_1V_IDX 				1

#if defined(__LPCXpresso__)
#define DSO_ADC_CHANNEL 		ADC_5
#else
#define DSO_ADC_CHANNEL 		ADC_0
#endif

#define DSO_PWM_CHANNEL 		PWM_1

#define DSO_ICON_W_OFFSET    	1
#define DSO_ICON_H_OFFSET    	2
#define DSO_ICON_DATA_OFFSET 	3

enum TriggerModes{
    TRIGGER_AUTO   = (1<<0),
    TRIGGER_NORMAL = (1<<1),
    TRIGGER_SINGLE = (1<<2),
    TRIGGER_STOP   = (1<<3),
    TRIGGER_READY  = (1<<4),
    TRIGGER_RISING_EDGE   = (1<<5),
    TRIGGER_FALLING_EDGE  = (1<<6)
};

enum DsoStates{
    DSO_RUN,
    DSO_STOP,
    DSO_READY
};

#define TRIGGER_MODE_MASK (TRIGGER_AUTO | TRIGGER_NORMAL | TRIGGER_SINGLE)
#define TRIGGER_STATUS_MASK (TRIGGER_STOP | TRIGGER_READY)
#define TRIGGER_EDGE_MASK (TRIGGER_RISING_EDGE | TRIGGER_FALLING_EDGE)


typedef struct{
	int16_t pos;        // holds position on display
	uint16_t color;     // channel color
	uint8_t active;     // active flag
    uint8_t scaleidx;   // holds the index of current voltage scale for channel
	int16_t *buffer;    // pointer for channel sample data
}Channel;

typedef struct{         //
    int16_t pos;
    uint16_t color;
    uint8_t  mode;
    uint8_t edge;
    uint16_t index;     // sample index for trigger
}Trigger;

typedef struct{
	uint8_t state;                      // current dso state
    uint16_t timebase;                  // timebase
	int16_t hpos;                       // horizontal position
	uint8_t channel;                    // current channel affected by control
	Trigger trigger;                    // trigger related data
	Channel channels[DSO_MAX_CHANNELS]; // channels array
	void *menudata;                     // pointer to parameters of callback
	uint8_t (*activeControl)(void *);   // function callback for current control
}Dso;

typedef struct{
	char *name;
	void *data;
	uint8_t (*function)(void *);
}Menuentry;

typedef struct{
	uint16_t x;         // X Absolute position
	uint16_t y;         // Y Absolute position
	uint16_t w;         // Width of menu
	uint16_t h;	        // Height of menu
	const char *title;  // Menu title
	Menuentry *items;   // pointer to items on menu
	uint8_t nitems;     // items count
	uint16_t fcolor;    // Text fore color
	uint16_t bcolor;    // Text back color
	uint16_t sfcolor;   // Selected text fore color
	uint16_t sbcolor;   // selected text back color
	int8_t  select;     // Selection holder
	uint8_t  visible;   // Visible flag
}Menu;

void DSO_Init(void);
void DSO_Run(uint8_t doloop);

#ifdef __cplusplus
}
#endif

#endif



