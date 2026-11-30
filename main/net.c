#include "net.h"

#include <string.h>

#include "board_config.h"
#include "esp_eth.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "lwip/ip4_addr.h"
#include "sdkconfig.h"

static const char *TAG = "net";

static esp_netif_t *s_netif;
static esp_timer_handle_t s_dhcp_timer;
static volatile bool s_link_up;
static volatile bool s_has_ip;

static void use_static_ip(void *arg)
{
    if (s_has_ip || !s_link_up) return;
    ESP_LOGW(TAG, "no DHCP answer, using static IP %s", CONFIG_CAPTAIR_STATIC_IP);
    esp_netif_dhcpc_stop(s_netif);
    esp_netif_ip_info_t ip = {0};
    ip.ip.addr = ipaddr_addr(CONFIG_CAPTAIR_STATIC_IP);
    ip.netmask.addr = ipaddr_addr(CONFIG_CAPTAIR_STATIC_NETMASK);
    ip.gw.addr = 0;
    ESP_ERROR_CHECK(esp_netif_set_ip_info(s_netif, &ip));
    s_has_ip = true;
}

static void on_eth_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    switch (id) {
    case ETHERNET_EVENT_CONNECTED:
        ESP_LOGI(TAG, "link up");
        s_link_up = true;
        s_has_ip = false;
        /* Try DHCP first; fall back to the static address if nobody answers. */
        esp_netif_dhcpc_start(s_netif);
        esp_timer_stop(s_dhcp_timer);
        esp_timer_start_once(s_dhcp_timer, (uint64_t)CONFIG_CAPTAIR_DHCP_TIMEOUT_S * 1000000ULL);
        break;
    case ETHERNET_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "link down");
        s_link_up = false;
        s_has_ip = false;
        esp_timer_stop(s_dhcp_timer);
        break;
    default:
        break;
    }
}

static void on_ip_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    ip_event_got_ip_t *ev = data;
    ESP_LOGI(TAG, "DHCP address " IPSTR, IP2STR(&ev->ip_info.ip));
    s_has_ip = true;
}

void net_init(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    esp_netif_config_t netif_cfg = ESP_NETIF_DEFAULT_ETH();
    s_netif = esp_netif_new(&netif_cfg);

    const esp_timer_create_args_t targs = {.callback = use_static_ip, .name = "dhcp_fb"};
    ESP_ERROR_CHECK(esp_timer_create(&targs, &s_dhcp_timer));

    eth_mac_config_t mac_cfg = ETH_MAC_DEFAULT_CONFIG();
    eth_esp32_emac_config_t emac_cfg = ETH_ESP32_EMAC_DEFAULT_CONFIG();
    emac_cfg.smi_gpio.mdc_num = BOARD_ETH_MDC;
    emac_cfg.smi_gpio.mdio_num = BOARD_ETH_MDIO;
    emac_cfg.interface = EMAC_DATA_INTERFACE_RMII;
    emac_cfg.clock_config.rmii.clock_mode = EMAC_CLK_EXT_IN;
    emac_cfg.clock_config.rmii.clock_gpio = (emac_rmii_clock_gpio_t)BOARD_ETH_REF_CLK;
    emac_cfg.emac_dataif_gpio.rmii.tx_en_num = BOARD_ETH_TX_EN;
    emac_cfg.emac_dataif_gpio.rmii.txd0_num = BOARD_ETH_TXD0;
    emac_cfg.emac_dataif_gpio.rmii.txd1_num = BOARD_ETH_TXD1;
    emac_cfg.emac_dataif_gpio.rmii.crs_dv_num = BOARD_ETH_CRS_DV;
    emac_cfg.emac_dataif_gpio.rmii.rxd0_num = BOARD_ETH_RXD0;
    emac_cfg.emac_dataif_gpio.rmii.rxd1_num = BOARD_ETH_RXD1;
    esp_eth_mac_t *mac = esp_eth_mac_new_esp32(&emac_cfg, &mac_cfg);

    eth_phy_config_t phy_cfg = ETH_PHY_DEFAULT_CONFIG();
    phy_cfg.phy_addr = BOARD_ETH_PHY_ADDR;
    phy_cfg.reset_gpio_num = BOARD_ETH_PHY_RST;
    esp_eth_phy_t *phy = BOARD_ETH_PHY_NEW(&phy_cfg);

    esp_eth_config_t eth_cfg = ETH_DEFAULT_CONFIG(mac, phy);
    esp_eth_handle_t eth = NULL;
    ESP_ERROR_CHECK(esp_eth_driver_install(&eth_cfg, &eth));
    ESP_ERROR_CHECK(esp_netif_attach(s_netif, esp_eth_new_netif_glue(eth)));

    ESP_ERROR_CHECK(esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, on_eth_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, on_ip_event, NULL));
    ESP_ERROR_CHECK(esp_eth_start(eth));
}

bool net_link_up(void) { return s_link_up; }

bool net_has_ip(void) { return s_has_ip; }

void net_get_ip(char *buf, size_t len)
{
    esp_netif_ip_info_t ip;
    if (s_netif && esp_netif_get_ip_info(s_netif, &ip) == ESP_OK && ip.ip.addr) {
        snprintf(buf, len, IPSTR, IP2STR(&ip.ip));
    } else {
        snprintf(buf, len, "–");
    }
}
