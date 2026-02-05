
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_ble_api.h"
#include "esp_gatts_api.h"
#include "esp_gatt_defs.h"

static const char *TAG = "BLE_SERVER";

    /* ================= UUIDs ================= */
// 16-byte Service UUID
static const uint8_t SERVICE_UUID[16] = {
    0xab,0x00,0xcb,0x0c,0xcd,0x00,0xc0,0xbc,
    0x0a,0xca,0xad,0x00,0xa1,0xbb,0x00,0x01
};

// 16-byte Characteristic UUID
static const uint8_t CHAR_UUID[16] = {
    0xab,0x10,0xcb,0x0c,0xcd,0x00,0xc0,0xbc,
    0x0a,0xca,0xad,0x00,0xa1,0xbb,0x00,0x02
};

static const uint16_t CCCD_UUID = ESP_GATT_UUID_CHAR_CLIENT_CONFIG;

/* ================= Handles ================= */

static uint16_t service_handle;
static uint16_t char_handle;
static uint16_t cccd_handle;
static esp_gatt_if_t gatts_if_global;
static uint16_t conn_id_global;

/* ================= Advertising ================= */

static esp_ble_adv_data_t adv_data = {
    .set_scan_rsp = false,
    .include_name = false,
    .service_uuid_len = 16,
    .p_service_uuid = SERVICE_UUID,
    .flag = ESP_BLE_ADV_FLAG_GEN_DISC |
            ESP_BLE_ADV_FLAG_BREDR_NOT_SPT,
};

static esp_ble_adv_params_t adv_params = {
    .adv_int_min = 0x20,
    .adv_int_max = 0x40,
    .adv_type = ADV_TYPE_IND,
    .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .channel_map = ADV_CHNL_ALL,
};

/* ================= GAP ================= */

static void gap_event_handler(esp_gap_ble_cb_event_t event,
                              esp_ble_gap_cb_param_t *param)
{
    if (event == ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT) {
        esp_ble_gap_start_advertising(&adv_params);
        ESP_LOGI(TAG, "Advertising started");
    }
}

/* ================= GATTS ================= */

static void gatts_event_handler(esp_gatts_cb_event_t event,
                                esp_gatt_if_t gatts_if,
                                esp_ble_gatts_cb_param_t *param)
{
    switch (event) {

    case ESP_GATTS_REG_EVT: {
        gatts_if_global = gatts_if;
        esp_ble_gap_config_adv_data(&adv_data);

        esp_gatt_srvc_id_t service_id = {
            .is_primary = true,
            .id.inst_id = 0,
            .id.uuid.len = ESP_UUID_LEN_128,
        };
        memcpy(service_id.id.uuid.uuid.uuid128, SERVICE_UUID, 16);

        esp_ble_gatts_create_service(gatts_if, &service_id, 4);
        break;
    }

    case ESP_GATTS_CREATE_EVT: { // Create Service and add characteristics
        service_handle = param->create.service_handle;
        esp_ble_gatts_start_service(service_handle);

        esp_bt_uuid_t char_uuid = {
            .len = ESP_UUID_LEN_128,
        };
        memcpy(char_uuid.uuid.uuid128, CHAR_UUID, 16);

        esp_ble_gatts_add_char(
            service_handle,
            &char_uuid,
            ESP_GATT_PERM_WRITE,
            ESP_GATT_CHAR_PROP_BIT_WRITE |
            ESP_GATT_CHAR_PROP_BIT_NOTIFY,
            NULL,
            NULL);
        break;
    }

    case ESP_GATTS_ADD_CHAR_EVT: {
        char_handle = param->add_char.attr_handle;

        esp_bt_uuid_t cccd_uuid = {
            .len = ESP_UUID_LEN_16,
            .uuid.uuid16 = CCCD_UUID,
        };

        esp_ble_gatts_add_char_descr(
            service_handle,
            &cccd_uuid,
            ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
            NULL,
            NULL);
        break;
    }

    case ESP_GATTS_ADD_CHAR_DESCR_EVT:
        cccd_handle = param->add_char_descr.attr_handle;
        break;

    case ESP_GATTS_CONNECT_EVT:
        conn_id_global = param->connect.conn_id;
        ESP_LOGI(TAG, "Client connected");
        break;

    case ESP_GATTS_WRITE_EVT:
        ESP_LOGI(TAG, "Received from client:");
        ESP_LOG_BUFFER_HEX(TAG, param->write.value, param->write.len);

        if (param->write.handle == cccd_handle) {
            ESP_LOGI(TAG, "Notifications enabled");
            break;
        }

        /* SEND HELLO BACK */
        uint8_t notify_data[] = "HELLO CLIENT";
        esp_ble_gatts_send_indicate(
            gatts_if_global,
            conn_id_global,
            char_handle,
            sizeof(notify_data),
            notify_data,
            false);
        break;

    default:
        break;
    }
}

/* ================= MAIN ================= */

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());

    esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);

    esp_bt_controller_config_t bt_cfg =
    BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_bt_controller_init(&bt_cfg));
    ESP_ERROR_CHECK(esp_bt_controller_enable(ESP_BT_MODE_BLE));

    ESP_ERROR_CHECK(esp_bluedroid_init());
    ESP_ERROR_CHECK(esp_bluedroid_enable());

    esp_ble_gap_register_callback(gap_event_handler);
    esp_ble_gatts_register_callback(gatts_event_handler);
    esp_ble_gatts_app_register(0);

    ESP_LOGI(TAG, "BLE Server Ready");
}
