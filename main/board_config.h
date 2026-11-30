#pragma once

/*
 * Guition JC1060P470C_I_W_Y (ESP32-P4 rev v3.x, 7" 1024x600 MIPI-DSI, JD9165, GT911, IP101 Ethernet).
 * Pins taken from Guition's schematic JC1060P470C_I_W_Y-V1.0 and their ESP-IDF 5.5.4 BSP
 * (https://github.com/guitionofficial/P4-series).
 */

/* Display */
#define BOARD_LCD_H_RES            1024
#define BOARD_LCD_V_RES            600
#define BOARD_LCD_RST              0
#define BOARD_LCD_BACKLIGHT        23      /* MP3202 boost EN, active high, PWM */
#define BOARD_DSI_LANES            2
#define BOARD_DSI_LANE_MBPS        750
#define BOARD_DSI_PHY_LDO_CHAN     3       /* LDO_VO3 -> VDD_MIPI_DPHY */
#define BOARD_DSI_PHY_LDO_MV       2500

/* Touch (GT911) */
#define BOARD_I2C_SDA              7
#define BOARD_I2C_SCL              8
#define BOARD_TOUCH_INT            21
#define BOARD_TOUCH_RST            22

/* Ethernet (IP101 RMII PHY, 50 MHz ref clock from PHY into GPIO50) */
#define BOARD_ETH_MDC              31
#define BOARD_ETH_MDIO             52
#define BOARD_ETH_PHY_RST          51
#define BOARD_ETH_PHY_ADDR         1
#define BOARD_ETH_REF_CLK          50
#define BOARD_ETH_TX_EN            49
#define BOARD_ETH_TXD0             34
#define BOARD_ETH_TXD1             35
#define BOARD_ETH_CRS_DV           28
#define BOARD_ETH_RXD0             29
#define BOARD_ETH_RXD1             30
#define BOARD_ETH_PHY_NEW(cfg)     esp_eth_phy_new_ip101(cfg)
