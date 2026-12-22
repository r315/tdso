#include "board.h"
#include "config.h"
#include "dso.h"
#include "libbutton.h"
#include "liblcd.h"
#include "tdso_util.h"

#if DSO_ENABLE_TEST_MODE
void TEST_Run(void);
#endif

void TDSO(void){

#if DSO_ENABLE_TEST_MODE
    BUTTON_Read();

    if(BUTTON_GetEvents() == BUTTON_PRESSED && BUTTON_GetValue() == BUTTON_CENTER){
        LCD_Bkl(ON);
        TEST_Run(); // Doesn't return
    }else
#endif
    {
        LCD_SetOrientation(LCD_LANDSCAPE);
        //LCD_Rotation(LCD_REVERSE_LANDSCAPE);
        DSO_Init();
        while(1){
          DSO_Run(ON);
        }
    }
}
