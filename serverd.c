#include "serverd.h"
#include "enet.h"
#include "kvsave.h"
#include "lwip_port/platform.h"
#include "lwip/etharp.h"
#include "lwip/init.h"
#include "lwip/tcp.h"
#include "lwip/timeouts.h"
#include "netif/ethernet.h"
#include <string.h>

enum { SERVER_PORT = 7379, MAX_LINE = 1024, CLIENT_COUNT = 4 };

typedef struct {
    bool used;
    bool discard;
    size_t length;
    char line[MAX_LINE + 1];
} Client;

static Client clients[CLIENT_COUNT];
static KvStore *kv;
static struct netif interface;
static bool running;

static char *skip_spaces(char *text)
{
    while (*text == ' ' || *text == '\t') {
        ++text;
    }
    return text;
}

static char *word(char **rest)
{
    char *start = skip_spaces(*rest);
    char *end = start;
    while (*end && *end != ' ' && *end != '\t') {
        ++end;
    }
    if (*end) {
        *end++ = '\0';
    }
    *rest = end;
    return start;
}

static bool equals(const char *a, const char *b)
{
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

static const char *execute(char *line)
{
    char *command = word(&line);
    char *key = word(&line);
    if (equals(command, "set")) {
        char *value = skip_spaces(line);
        if (!*key || !*value) {
            return "usage: set KEY VALUE";
        }
        return kvstore_update(kv, key, value);
    }
    if (equals(command, "get")) {
        if (!*key || *skip_spaces(line)) {
            return "usage: get KEY";
        }
        const char *value = kvstore_get(kv, key);
        return value ? value : "not found";
    }
    return "commands: set KEY VALUE, get KEY";
}

static bool reply(struct tcp_pcb *pcb, const char *text)
{
    size_t length = strlen(text);
    if (length > MAX_LINE) {
        text = "value too long for TCP reply";
        length = strlen(text);
    }
    char response[MAX_LINE + 2];
    memcpy(response, text, length);
    response[length] = '\r';
    response[length + 1] = '\n';
    return tcp_write(pcb, response, length + 2, TCP_WRITE_FLAG_COPY) == ERR_OK;
}

static void client_error(void *arg, err_t error)
{
    (void)error;
    Client *client = arg;
    client->used = false;
}

static err_t client_receive(void *arg, struct tcp_pcb *pcb, struct pbuf *packet, err_t error)
{
    Client *client = arg;
    if (!packet) {
        tcp_arg(pcb, NULL);
        tcp_err(pcb, NULL);
        tcp_recv(pcb, NULL);
        client->used = false;
        if (tcp_close(pcb) != ERR_OK) {
            tcp_abort(pcb);
            return ERR_ABRT;
        }
        return ERR_OK;
    }

    bool ok = error == ERR_OK;
    for (struct pbuf *part = packet; part && ok; part = part->next) {
        const unsigned char *bytes = part->payload;
        for (unsigned i = 0; i < part->len && ok; ++i) {
            unsigned char ch = bytes[i];
            if (ch == '\n') {
                if (client->length && client->line[client->length - 1] == '\r') {
                    --client->length;
                }
                client->line[client->length] = '\0';
                ok = reply(pcb, client->discard ? "invalid or oversized line" :
                           execute(client->line));
                client->length = 0;
                client->discard = false;
            } else if (ch == 0 || client->length == MAX_LINE) {
                client->discard = true;
            } else if (!client->discard) {
                client->line[client->length++] = ch;
            }
        }
    }

    if (ok) {
        tcp_recved(pcb, packet->tot_len);
    }
    pbuf_free(packet);
    if (!ok) {
        tcp_abort(pcb);
        return ERR_ABRT;
    }

    tcp_output(pcb);
    return ERR_OK;
}

static err_t accept_client(void *arg, struct tcp_pcb *pcb, err_t error)
{
    (void)arg;
    if (error != ERR_OK || !pcb) {
        return ERR_VAL;
    }
    for (unsigned i = 0; i < CLIENT_COUNT; ++i) {
        Client *client = &clients[i];
        if (!client->used) {
            client->used = true;
            client->discard = false;
            client->length = 0;
            tcp_arg(pcb, client);
            tcp_err(pcb, client_error);
            tcp_recv(pcb, client_receive);
            return ERR_OK;
        }
    }
    tcp_abort(pcb);
    return ERR_ABRT;
}

static err_t send_frame(struct netif *netif, struct pbuf *packet)
{
    (void)netif;
    unsigned char frame[1514];
    if (packet->tot_len > sizeof frame ||
        pbuf_copy_partial(packet, frame, packet->tot_len, 0) != packet->tot_len) {
        return ERR_BUF;
    }
    return enet_send(frame, packet->tot_len) ? ERR_OK : ERR_MEM;
}

static err_t setup_interface(struct netif *netif)
{
    if (!enet_start(netif->hwaddr)) {
        return ERR_IF;
    }
    netif->name[0] = 'e';
    netif->name[1] = 'n';
    netif->hwaddr_len = 6;
    netif->mtu = 1500;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
    netif->output = etharp_output;
    netif->linkoutput = send_frame;
    return ERR_OK;
}

bool serverd_start(KvStore *store)
{
    if (!lwip_clock_start()) {
        return false;
    }
    lwip_init();

    // QEMU's user network uses this guest address and gateway.
    ip4_addr_t address, subnet, gateway;
    IP4_ADDR(&address, 10, 0, 2, 15);
    IP4_ADDR(&subnet, 255, 255, 255, 0);
    IP4_ADDR(&gateway, 10, 0, 2, 2);
    if (!netif_add(&interface, &address, &subnet, &gateway, NULL,
                   setup_interface, ethernet_input)) {
        return false;
    }
    netif_set_default(&interface);
    netif_set_link_up(&interface);
    netif_set_up(&interface);

    struct tcp_pcb *pcb = tcp_new();
    if (!pcb) {
        return false;
    }
    if (tcp_bind(pcb, IP_ADDR_ANY, SERVER_PORT) != ERR_OK) {
        tcp_abort(pcb);
        return false;
    }
    struct tcp_pcb *listener = tcp_listen(pcb);
    if (!listener) {
        tcp_abort(pcb);
        return false;
    }
    kv = store;
    tcp_accept(listener, accept_client);
    running = true;
    return true;
}

void serverd_poll(void)
{
    if (!running) {
        return;
    }

    unsigned char frame[1514];
    for (unsigned i = 0; i < 8; ++i) {
        size_t length = enet_receive(frame, sizeof frame);
        if (!length) {
            break;
        }
        struct pbuf *packet = pbuf_alloc(PBUF_RAW, length, PBUF_POOL);
        if (packet && (pbuf_take(packet, frame, length) != ERR_OK ||
                       interface.input(packet, &interface) != ERR_OK)) {
            pbuf_free(packet);
        }
    }
    sys_check_timeouts();
}
