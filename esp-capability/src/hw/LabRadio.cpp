#include "LabRadio.h"

#include "../core/NetworkWifi.h"

#include <stdio.h>
#include <string.h>

#include <WiFi.h>
#include <esp_wifi.h>

namespace caphw {
namespace {

const char* kSsid = "cap-sweep";

void ramStorage() {
    networkHoldRadio(true);
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_wifi_set_ps(WIFI_PS_NONE);
}

bool channelOk(int channel) {
    return channel >= 1 && channel <= 13;
}

void printAp(const char* cmd, int requested, esp_err_t err) {
    uint8_t primary = 0;
    wifi_second_chan_t second = WIFI_SECOND_CHAN_NONE;
    esp_wifi_get_channel(&primary, &second);
    wifi_bandwidth_t bw = WIFI_BW_HT20;
    esp_wifi_get_bandwidth(WIFI_IF_AP, &bw);
    wifi_sta_list_t stations = {};
    esp_wifi_ap_get_sta_list(&stations);
    Serial.printf(
        "{\"cmd\":\"%s\",\"ok\":%d,\"req\":%d,\"channel\":%u,\"second\":%u,\"bandwidth\":%u,\"stations\":%u,\"err\":%d}\n",
        cmd, err == ESP_OK ? 1 : 0, requested, primary, static_cast<unsigned>(second),
        bw == WIFI_BW_HT40 ? 40u : 20u, stations.num, static_cast<int>(err));
}

}  // namespace

void labStartAp(int channel) {
    if (!channelOk(channel)) {
        Serial.println("{\"cmd\":\"ap\",\"ok\":0,\"err\":-1}");
        return;
    }
    ramStorage();
    WiFi.mode(WIFI_AP);
    const bool up = WiFi.softAP(kSsid, nullptr, channel);
    esp_err_t err = up ? ESP_OK : ESP_FAIL;
    if (up) {
        err = esp_wifi_set_bandwidth(WIFI_IF_AP, WIFI_BW_HT20);
        if (err == ESP_OK) {
            err = esp_wifi_set_channel(static_cast<uint8_t>(channel), WIFI_SECOND_CHAN_NONE);
        }
    }
    printAp("ap", channel, err);
}

void labSetChannel(int channel) {
    if (!channelOk(channel)) {
        Serial.println("{\"cmd\":\"apch\",\"ok\":0,\"err\":-1}");
        return;
    }
    ramStorage();
    const esp_err_t err = esp_wifi_set_channel(static_cast<uint8_t>(channel), WIFI_SECOND_CHAN_NONE);
    printAp("apch", channel, err);
}

void labJoinSweep() {
    ramStorage();
    WiFi.mode(WIFI_STA);
    esp_wifi_disconnect();
    wifi_config_t conf = {};
    strncpy(reinterpret_cast<char*>(conf.sta.ssid), kSsid, sizeof(conf.sta.ssid) - 1);
    conf.sta.threshold.authmode = WIFI_AUTH_OPEN;
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    const esp_err_t cfg = esp_wifi_set_config(WIFI_IF_STA, &conf);
    const esp_err_t bw = esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20);
    const esp_err_t conn = esp_wifi_connect();
    const esp_err_t err = cfg != ESP_OK ? cfg : (bw != ESP_OK ? bw : conn);
    Serial.printf("{\"cmd\":\"join\",\"ok\":%d,\"err\":%d}\n", err == ESP_OK ? 1 : 0, static_cast<int>(err));
}

void labPrintWifi() {
    wifi_mode_t mode = WIFI_MODE_NULL;
    esp_wifi_get_mode(&mode);
    if ((mode & WIFI_MODE_AP) != 0 && (mode & WIFI_MODE_STA) == 0) {
        printAp("wifi", 0, ESP_OK);
        return;
    }
    uint8_t primary = 0;
    wifi_second_chan_t second = WIFI_SECOND_CHAN_NONE;
    esp_wifi_get_channel(&primary, &second);
    wifi_bandwidth_t bw = WIFI_BW_HT20;
    esp_wifi_get_bandwidth(WIFI_IF_STA, &bw);
    wifi_ap_record_t ap = {};
    const bool assoc = esp_wifi_sta_get_ap_info(&ap) == ESP_OK;
    char bssid[18] = "";
    char ssid[33] = "";
    int rssi = 0;
    unsigned apBw = 0;
    if (assoc) {
        snprintf(bssid, sizeof(bssid), "%02x:%02x:%02x:%02x:%02x:%02x", ap.bssid[0], ap.bssid[1], ap.bssid[2], ap.bssid[3],
                 ap.bssid[4], ap.bssid[5]);
        snprintf(ssid, sizeof(ssid), "%s", reinterpret_cast<const char*>(ap.ssid));
        rssi = ap.rssi;
        apBw = ap.bandwidth == WIFI_BW_HT40 ? 40u : 20u;
    }
    Serial.printf(
        "{\"cmd\":\"wifi\",\"role\":\"sta\",\"assoc\":%u,\"channel\":%u,\"second\":%u,\"bandwidth\":%u,\"ap_bandwidth\":%u,"
        "\"rssi\":%d,\"bssid\":\"%s\",\"ssid\":\"%s\"}\n",
        assoc ? 1u : 0u, primary, static_cast<unsigned>(second), bw == WIFI_BW_HT40 ? 40u : 20u, apBw, rssi, bssid, ssid);
}

}  // namespace caphw
