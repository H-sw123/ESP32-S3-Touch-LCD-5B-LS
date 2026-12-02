/*****************************************************************************
* | File      	:   TOUCH.c
* | Author      :
* | Function    :   GT911触摸驱动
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
#include "TOUCH.h"

// static lv_obj_t * label2;
static const char *TAG = "GT911";

esp_lcd_touch_handle_t tp_handle = NULL; // Declare a handle for the touch panel
// Function to initialize the GT911 touch controller
lv_indev_t * touch_gt911_init(lv_display_t *disp)
{
    esp_lcd_panel_io_handle_t tp_io_handle = NULL;  // Declare a handle for touch panel I/O
    // Configure the I2C communication settings for the GT911 touch controller
    const esp_lcd_panel_io_i2c_config_t tp_io_config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();

    ESP_LOGI(TAG, "Initialize I2C panel IO");  // Log I2C panel I/O initialization
    // Create a new I2C panel I/O handle for the touch controller
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c(I2C_MASTER_NUM, &tp_io_config, &tp_io_handle));

    ESP_LOGI(TAG, "Initialize touch controller GT911");  // Log touch controller initialization
    // Configure the touch controller with necessary settings (coordinates, GPIO pins, etc.)
    const esp_lcd_touch_config_t tp_cfg = {
        .x_max = BSP_LCD_H_RES,  // Set the maximum X coordinate based on screen resolution
        .y_max = BSP_LCD_V_RES,  // Set the maximum Y coordinate based on screen resolution
        .rst_gpio_num = EXAMPLE_PIN_NUM_TOUCH_RST,  // GPIO number for reset
        .int_gpio_num = EXAMPLE_PIN_NUM_TOUCH_INT,  // GPIO number for interrupt
        .levels = {
            .reset = 0,  // Low level for reset
            .interrupt = 0,  // Low level for interrupt
        },
        .flags = {
            .swap_xy = 0,  // No swap of X and Y coordinates
            .mirror_x = 0,  // No mirroring of X axis
            .mirror_y = 0,  // No mirroring of Y axis
        },
    };

    // Create a new touch controller instance using the configured I2C and settings
    ESP_ERROR_CHECK(esp_lcd_touch_new_i2c_gt911(tp_io_handle, &tp_cfg, &tp_handle));

	/* Add touch input (for selected screen) */
    const lvgl_port_touch_cfg_t touch_cfg = {
        .disp = disp,
        .handle = tp_handle,
    };

    return lvgl_port_add_touch(&touch_cfg);
}

uint8_t s_GT911_CfgParams[]=
{
    0x5B,0x00,0x04,0x58,0x02,0x0A,0x3D,0x20,0x22,0x08,
	0x28,0x08,0x46,0x32,0x03,0x05,0x00,0x00,0x00,0x00,
	0x55,0x55,0x08,0x17,0x19,0x1C,0x14,0x8B,0x2B,0x0D,
	0xCD,0xCF,0xB2,0x04,0x00,0x00,0x00,0x99,0x03,0x1D,
	0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0xB4,0xEF,0x9E,0xF5,0xF4,0x07,0x00,0x00,0x04,
	0x7D,0xB9,0x00,0x77,0xC4,0x00,0x72,0xCF,0x00,0x6D,
	0xDB,0x00,0x68,0xE8,0x00,0x68,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x1A,0x18,0x16,0x14,0x12,0x10,0x0E,0x0C,
	0x0A,0x08,0x06,0x04,0x02,0xFF,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x26,0x24,0x22,0x21,0x20,0x1F,0x1E,0x1D,
	0x1C,0x18,0x16,0x13,0x12,0x10,0x0F,0x0C,0x0A,0x08,
	0x06,0x04,0x02,0x00,0xFF,0xFF,0xFF,0xFF,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0xCE,0x00
};

void GT911_RD_Reg(uint16_t reg,uint8_t *buf,uint8_t len)
{
    DEV_I2C_Write_Read_nByte(GT911_ADDR, reg, buf, len);
}

void GT911_WR_Reg(uint16_t reg,uint8_t *buf,uint8_t len)
{
    uint8_t newArray[len+2];
    uint8_t valuesToAdd[] = {reg>>8, reg&0XFF};
    memcpy(newArray, valuesToAdd, 2);
    memcpy(newArray + 2, buf, len);
    DEV_I2C_Write_nByte(GT911_ADDR, newArray, len+2);				
}

uint8_t GT911_ReadStatue(void)
{
	uint8_t buf[4];
	GT911_RD_Reg(GT911_PRODUCT_ID_REG, (uint8_t *)&buf[0], 3);
	GT911_RD_Reg(GT911_CONFIG_REG, (uint8_t *)&buf[3], 1);
	if ((buf[0]==0xff) && (buf[0]==0xff) && (buf[0]==0xff) && (buf[0]==0xff))
	{
		
	}
	// printf("TouchPad_ID:%c,%c,%c\r\nTouchPad_Config_Version:%d\r\n",buf[0],buf[1],buf[2],buf[3]);
	return buf[3];
}

uint16_t GT911_ReadFirmwareVersion(void)
{
	uint8_t buf[2];

	GT911_RD_Reg(GT911_FIRMWARE_VERSION_REG, buf, 2);

	// printf("FirmwareVersion:%2x\r\n",(((uint16_t)buf[1] << 8) + buf[0]));
	return ((uint16_t)buf[1] << 8) + buf[0];
}

void send_fw()
{
    uint8_t config_Checksum = 0,i;
    GT911_RD_Reg(GT911_CONFIG_REG, (uint8_t *)&s_GT911_CfgParams[0], 186);

	for(i=0;i<sizeof(s_GT911_CfgParams)-2;i++)
	{
		config_Checksum += s_GT911_CfgParams[i];
		
		// printf("0x%02X  ", s_GT911_CfgParams[i]);
		// if ((i+1)%10==0)
		// 	printf("\r\n");
	}
	// printf("0x%02X  0x%02X\r\nconfig_Checksum=0x%2X\r\n", s_GT911_CfgParams[184],s_GT911_CfgParams[185], ((~config_Checksum)+1)&0xff);

	if (s_GT911_CfgParams[184] == (((~config_Checksum)+1)&0xff))
	{
		// printf("READ CONFIG SUCCESS!\r\n");
		// printf("%d*%d\r\n",s_GT911_CfgParams[2]<<8|s_GT911_CfgParams[1],s_GT911_CfgParams[4]<<8|s_GT911_CfgParams[3]);
		
		if ((BSP_LCD_H_RES != (s_GT911_CfgParams[2]<<8|s_GT911_CfgParams[1])) || (BSP_LCD_V_RES != (s_GT911_CfgParams[4]<<8|s_GT911_CfgParams[3])))
		{	
			// s_GT911_CfgParams[0] = 0X5B;
			s_GT911_CfgParams[1] = BSP_LCD_H_RES&0xff;
			s_GT911_CfgParams[2] = BSP_LCD_H_RES>>8;
			s_GT911_CfgParams[3] = BSP_LCD_V_RES&0xff;
			s_GT911_CfgParams[4] = BSP_LCD_V_RES>>8;
			s_GT911_CfgParams[185] = 1;
			
			// printf("%d*%d\r\n",s_GT911_CfgParams[2]<<8|s_GT911_CfgParams[1],s_GT911_CfgParams[4]<<8|s_GT911_CfgParams[3]);
		
			config_Checksum = 0;
			for(i=0;i<sizeof(s_GT911_CfgParams)-2;i++)
			{
				config_Checksum += s_GT911_CfgParams[i];
			}
			s_GT911_CfgParams[184] = (~config_Checksum)+1;
		
			// printf("config_Checksum=0x%2X\r\n",s_GT911_CfgParams[184]);
			
			// printf("\r\n*************************\r\n");
			// for(i=0;i<sizeof(s_GT911_CfgParams);i++)
			// {			
			// 	printf("0x%02X  ", s_GT911_CfgParams[i]);
			// 	if ((i+1)%10==0)
			// 		printf("\r\n");
			// }
			// printf("\r\n*************************\r\n");
			GT911_WR_Reg(GT911_CONFIG_REG, (uint8_t *)s_GT911_CfgParams, sizeof(s_GT911_CfgParams));
			
			
			GT911_RD_Reg(GT911_CONFIG_REG, (uint8_t *)&s_GT911_CfgParams[0], 186);

			config_Checksum = 0;
			for(i=0;i<sizeof(s_GT911_CfgParams)-2;i++)
			{
				config_Checksum += s_GT911_CfgParams[i];
				
				// printf("0x%02X,  ", s_GT911_CfgParams[i]);
				// if ((i+1)%10==0)
				// 	printf("\r\n");
			}
			// printf("0x%02X  ", s_GT911_CfgParams[184]);
			// printf("0x%02X  ", s_GT911_CfgParams[185]);
			// printf("\r\n");
			// printf("config_Checksum=0x%2X\r\n",((~config_Checksum)+1)&0xff);
		}
		
	}
}
