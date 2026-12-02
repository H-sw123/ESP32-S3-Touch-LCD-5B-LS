/*****************************************************************************
* | File      	:   TOUCH.h
* | Author      :
* | Function    :   Hardware underlying interface
* | Info        :
*----------------
* |	This version:   V1.0
* | Date        :   2024-02-05
* | Info        :
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documnetation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of theex Software, and to permit persons to  whom the Software is
# furished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS OR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
# THE SOFTWARE.
******************************************************************************/
#ifndef _TOUCH_H_
#define _TOUCH_H_

#include "LCD.h"
#include "DEV_Config.h"
#include "lvgl.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_lvgl_port.h"

#define EXAMPLE_PIN_NUM_TOUCH_RST       (-1)            // Reset pin for the touch controller (set to -1 if not used)
#define EXAMPLE_PIN_NUM_TOUCH_INT       (GPIO_NUM_4)    // Interrupt pin for the touch controller

#define GT911_ADDR			0X5D	//从机地址

#define GT911_COMMAND_REG   			0x8040	/* 实时命令 */
#define GT911_CONFIG_REG				0x8047	/* 配置参数寄存器 */
#define GT911_PRODUCT_ID_REG 			0x8140 	/* Product ID */
#define GT911_FIRMWARE_VERSION_REG      0x8144  /* 固件版本号 */
#define GT911_READ_XY_REG 				0x814E	/* 坐标寄存器 */

lv_indev_t * touch_gt911_init(lv_display_t *disp);
uint8_t GT911_ReadStatue(void);
uint16_t GT911_ReadFirmwareVersion(void);
void send_fw();
#endif
