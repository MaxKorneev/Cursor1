#include <string.h>
#include <stdio.h>
#include "esp_log.h"
#include "esp_http_server.h"
#include "lwip/ip4_addr.h"

#include "http_portal.h"

static const char *TAG = "http";
static httpd_handle_t s_server = NULL;
static ip4_addr_t s_ip;

static esp_err_t handle_root(httpd_req_t *req) {
    const char *html =
        "<!doctype html><html><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>Регистрация</title>"
        "<style>body{font-family:sans-serif;margin:2rem}form{max-width:420px}" 
        "label{display:block;margin:.5rem 0 .25rem}input,button{width:100%;padding:.75rem;margin:.25rem 0}"
        "</style></head><body>"
        "<h2>Подключение к сети</h2>"
        "<p>Пожалуйста, пройдите регистрацию для доступа к интернету.</p>"
        "<form method=\"POST\" action=\"/register\">"
        "<label>Имя</label><input name=\"name\" required>"
        "<label>Email</label><input name=\"email\" type=\"email\" required>"
        "<button type=\"submit\">Зарегистрироваться</button>"
        "</form></body></html>";

    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, html, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t handle_register(httpd_req_t *req) {
    char buf[256];
    int len = httpd_req_recv(req, buf, sizeof(buf)-1);
    if (len < 0) len = 0;
    buf[len] = 0;
    ESP_LOGI(TAG, "Registration data: %s", buf);

    const char *ok =
        "<!doctype html><html><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>Спасибо</title></head><body>"
        "<h3>Спасибо! Доступ открыт.</h3>"
        "</body></html>";
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, ok, HTTPD_RESP_USE_STRLEN);
}

// Apple captive network assistant
static esp_err_t handle_hotspot_detect(httpd_req_t *req) {
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "/");
    return httpd_resp_send(req, NULL, 0);
}

// Android captive portal detection
static esp_err_t handle_generate_204(httpd_req_t *req) {
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "/");
    return httpd_resp_send(req, NULL, 0);
}

// Windows /connecttest
static esp_err_t handle_ms_connecttest(httpd_req_t *req) {
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "/");
    return httpd_resp_send(req, NULL, 0);
}

static esp_err_t handle_any(httpd_req_t *req) {
    // Redirect any unknown host/path to the portal root
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "/");
    return httpd_resp_send(req, NULL, 0);
}

static void register_uri(httpd_handle_t server) {
    httpd_uri_t root = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = handle_root,
        .user_ctx = NULL
    };
    httpd_register_uri_handler(server, &root);

    httpd_uri_t reg = {
        .uri = "/register",
        .method = HTTP_POST,
        .handler = handle_register,
        .user_ctx = NULL
    };
    httpd_register_uri_handler(server, &reg);

    // Captive portal detection endpoints
    httpd_uri_t apple = { .uri = "/hotspot-detect.html", .method = HTTP_GET, .handler = handle_hotspot_detect, .user_ctx = NULL };
    httpd_register_uri_handler(server, &apple);

    httpd_uri_t android = { .uri = "/generate_204", .method = HTTP_GET, .handler = handle_generate_204, .user_ctx = NULL };
    httpd_register_uri_handler(server, &android);

    httpd_uri_t ms1 = { .uri = "/ncsi.txt", .method = HTTP_GET, .handler = handle_ms_connecttest, .user_ctx = NULL };
    httpd_register_uri_handler(server, &ms1);

    httpd_uri_t ms2 = { .uri = "/connecttest.txt", .method = HTTP_GET, .handler = handle_ms_connecttest, .user_ctx = NULL };
    httpd_register_uri_handler(server, &ms2);

    // Catch-all redirect for any path
    httpd_uri_t any = { .uri = "/*", .method = HTTP_GET, .handler = handle_any, .user_ctx = NULL };
    httpd_register_uri_handler(server, &any);
}

void http_portal_start(ip4_addr_t ip) {
    s_ip = ip;
    if (s_server) return;

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.lru_purge_enable = true;
    config.uri_match_fn = httpd_uri_match_wildcard;

    if (httpd_start(&s_server, &config) == ESP_OK) {
        register_uri(s_server);
        ESP_LOGI(TAG, "HTTP portal started at http://%s/", ip4addr_ntoa(&s_ip));
    } else {
        ESP_LOGE(TAG, "Failed to start HTTP server");
    }
}

void http_portal_stop(void) {
    if (s_server) {
        httpd_stop(s_server);
        s_server = NULL;
    }
}