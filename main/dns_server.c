#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "lwip/ip_addr.h"
#include "lwip/netdb.h"
#include "lwip/err.h"
#include <errno.h>
 
#include "dns_server.h"
 
static const char *TAG = "dns";
 
#define DNS_PORT 53
#define DNS_MAX_LEN 512
 
static ip4_addr_t s_redirect_ip;
static int s_sock = -1;
static TaskHandle_t s_task = NULL;
 
#pragma pack(push, 1)
typedef struct {
    uint16_t id;
    uint16_t flags;
    uint16_t qdcount;
    uint16_t ancount;
    uint16_t nscount;
    uint16_t arcount;
} dns_header_t;
#pragma pack(pop)

static uint16_t read_u16(const uint8_t *p) {
    return (uint16_t)((p[0] << 8) | p[1]);
}
static void write_u16(uint8_t *p, uint16_t v) {
    p[0] = (v >> 8) & 0xFF;
    p[1] = v & 0xFF;
}

static int skip_name(const uint8_t *msg, int len, int off) {
    int i = off;
    while (i < len) {
        uint8_t c = msg[i++];
        if ((c & 0xC0) == 0xC0) { // pointer
            if (i >= len) return -1;
            return i + 1;
        }
        if (c == 0) return i;
        i += c;
    }
    return -1;
}

static int build_name_pointer(uint8_t *out, int ptr) {
    out[0] = 0xC0 | ((ptr >> 8) & 0x3F);
    out[1] = ptr & 0xFF;
    return 2;
}

static void dns_task(void *arg) {
    struct sockaddr_in listen_addr = {0};
    listen_addr.sin_family = AF_INET;
    listen_addr.sin_port = htons(DNS_PORT);
    listen_addr.sin_addr.s_addr = htonl(INADDR_ANY);

    s_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s_sock < 0) {
        ESP_LOGE(TAG, "socket failed: %d", errno);
        vTaskDelete(NULL);
        return;
    }

    if (bind(s_sock, (struct sockaddr *)&listen_addr, sizeof(listen_addr)) < 0) {
        ESP_LOGE(TAG, "bind failed: %d", errno);
        close(s_sock);
        s_sock = -1;
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "DNS server started on port %d", DNS_PORT);

    uint8_t buf[DNS_MAX_LEN];
    while (1) {
        struct sockaddr_in from;
        socklen_t fromlen = sizeof(from);
        int n = recvfrom(s_sock, buf, sizeof(buf), 0, (struct sockaddr *)&from, &fromlen);
        if (n <= 0) {
            if (errno == EINTR) continue;
            ESP_LOGW(TAG, "recvfrom error: %d", errno);
            continue;
        }
        if (n < (int)sizeof(dns_header_t)) continue;

        dns_header_t *hdr = (dns_header_t *)buf;
        uint16_t qdcount = ntohs(hdr->qdcount);

        int off = sizeof(dns_header_t);
        int qname_ptr = off;

        // Parse only first question
        off = skip_name(buf, n, off);
        if (off < 0 || off + 4 > n) continue;
        uint16_t qtype = read_u16(&buf[off]);
        uint16_t qclass = read_u16(&buf[off + 2]);
        off += 4;

        // Prepare response
        uint8_t resp[DNS_MAX_LEN];
        memcpy(resp, buf, n);
        dns_header_t *rh = (dns_header_t *)resp;
        rh->flags = htons(0x8180); // standard response, recursion not available
        rh->qdcount = htons(1);
        rh->ancount = htons(1);
        rh->nscount = 0;
        rh->arcount = 0;

        int rlen = off; // copy original question

        // Answer
        rlen += build_name_pointer(&resp[rlen], qname_ptr); // name pointer to original qname
        write_u16(&resp[rlen], htons(1)); rlen += 2; // type A
        write_u16(&resp[rlen], htons(1)); rlen += 2; // class IN
        write_u16(&resp[rlen], 0); rlen += 2; // TTL high
        write_u16(&resp[rlen], htons(30)); rlen += 2; // TTL low (30s)
        write_u16(&resp[rlen], htons(4)); rlen += 2; // RDLENGTH 4
        resp[rlen++] = ip4_addr1(&s_redirect_ip);
        resp[rlen++] = ip4_addr2(&s_redirect_ip);
        resp[rlen++] = ip4_addr3(&s_redirect_ip);
        resp[rlen++] = ip4_addr4(&s_redirect_ip);

        sendto(s_sock, resp, rlen, 0, (struct sockaddr *)&from, fromlen);
    }
}

void dns_server_start(ip4_addr_t ip) {
    s_redirect_ip = ip;
    if (s_task) return;
    xTaskCreatePinnedToCore(dns_task, "dns_task", 4096, NULL, 4, &s_task, tskNO_AFFINITY);
}

void dns_server_stop(void) {
    if (s_sock >= 0) {
        close(s_sock);
        s_sock = -1;
    }
    if (s_task) {
        vTaskDelete(s_task);
        s_task = NULL;
    }
}