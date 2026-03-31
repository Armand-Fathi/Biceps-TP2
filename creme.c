#include "creme.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <signal.h>
#include <errno.h>

#define PORT 9998
#define BUFSIZE 512
#define MAX_PEERS 255
#define PSEUDO_LEN 64
#define MAGIC "BEUIP"
#define BCAST_IP "192.168.88.255"
#define LOCAL_IP "127.0.0.1"
#define LOOPBACK_IP 0x7F000001UL

#ifdef TRACE
#define TRACE_PRINTF(...) printf(__VA_ARGS__)
#define TRACE_FPRINTF(...) fprintf(__VA_ARGS__)
#else
#define TRACE_PRINTF(...) do { } while (0)
#define TRACE_FPRINTF(...) do { } while (0)
#endif

typedef struct {
    unsigned long ip;
    char pseudo[PSEUDO_LEN];
} Peer;

static Peer peers[MAX_PEERS];
static int peer_count = 0;
volatile sig_atomic_t server_running = 1;

/* ---- Fonctions utilitaires communes (static) ---- */
static void build_message_1str(char *msg, char code, const char *text) {
    msg[0] = code;
    memcpy(msg + 1, MAGIC, 5);
    if (text) {
        strcpy(msg + 6, text);
    } else {
        msg[6] = '\0';
    }
}

static void build_message_2str(char *msg, char code, const char *s1, const char *s2) {
    size_t n1;
    msg[0] = code;
    memcpy(msg + 1, MAGIC, 5);
    strcpy(msg + 6, s1);
    n1 = strlen(s1);
    strcpy(msg + 6 + n1 + 1, s2);
}

static char *addrip(unsigned long A) {
    static char b[16];
    sprintf(b, "%u.%u.%u.%u",
            (unsigned int)((A >> 24) & 0xFF),
            (unsigned int)((A >> 16) & 0xFF),
            (unsigned int)((A >> 8) & 0xFF),
            (unsigned int)(A & 0xFF));
    return b;
}

static void add_peer(unsigned long ip, const char *pseudo) {
    if (!pseudo || *pseudo == '\0') return;
    for (int i = 0; i < peer_count; i++) {
        if (peers[i].ip == ip && strcmp(peers[i].pseudo, pseudo) == 0) return;
    }
    if (peer_count >= MAX_PEERS) return;
    peers[peer_count].ip = ip;
    strncpy(peers[peer_count].pseudo, pseudo, PSEUDO_LEN - 1);
    peers[peer_count].pseudo[PSEUDO_LEN - 1] = '\0';
    peer_count++;
}

static void list_peers(void) {
    printf("Liste des presents (%d):\n", peer_count);
    for (int i = 0; i < peer_count; i++) {
        printf(" - %s : %s\n", peers[i].pseudo, addrip(peers[i].ip));
    }
}

static int send_code9_to_ip(int sid, unsigned long ip_host, const char *message) {
    struct sockaddr_in dst;
    char out[BUFSIZE];
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(PORT);
    dst.sin_addr.s_addr = htonl(ip_host);
    memset(out, 0, sizeof(out));
    build_message_1str(out, '9', message);
    return sendto(sid, out, 6 + strlen(message) + 1, 0, (struct sockaddr *)&dst, sizeof(dst));
}

static void handle_sigterm(int sig) {
    (void)sig;
    server_running = 0; // Déclenche la sortie de la boucle recvfrom
}

int run_servbeuip(const char *pseudo) {
    int sid;
    int yes = 1;
    char buffer[BUFSIZE];
    struct sockaddr_in servaddr, bcastaddr, cliaddr;
    socklen_t ls;

    // Configuration du signal handler pour le 'beuip stop'
    struct sigaction sa;
    sa.sa_handler = handle_sigterm;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; // Pas de SA_RESTART, on veut interrompre recvfrom
    sigaction(SIGTERM, &sa, NULL);

    sid = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sid < 0) { perror("socket"); return 2; }
    if (setsockopt(sid, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes)) < 0) { perror("setsockopt"); return 3; }

    bzero(&servaddr, sizeof(servaddr));
    servaddr.sin_family = AF_INET;
    servaddr.sin_port = htons(PORT);
    servaddr.sin_addr.s_addr = INADDR_ANY;

    if (bind(sid, (struct sockaddr *)&servaddr, sizeof(servaddr)) < 0) { perror("bind"); return 4; }

    bzero(&bcastaddr, sizeof(bcastaddr));
    bcastaddr.sin_family = AF_INET;
    bcastaddr.sin_port = htons(PORT);
    inet_pton(AF_INET, BCAST_IP, &bcastaddr.sin_addr);

    // Message Broadcast initial (Code 1)
    memset(buffer, 0, sizeof(buffer));
    build_message_1str(buffer, '1', pseudo);
    sendto(sid, buffer, 6 + strlen(pseudo) + 1, 0, (struct sockaddr *)&bcastaddr, sizeof(bcastaddr));
    TRACE_PRINTF("[TRACE] Serveur demarre: broadcast envoye (pseudo=%s)\n", pseudo);

    while (server_running) {
        ls = sizeof(cliaddr);
        int n = recvfrom(sid, buffer, BUFSIZE - 1, 0, (struct sockaddr *)&cliaddr, &ls);
        if (n < 0) {
            if (errno == EINTR) continue; // Si interrompu par signal, la boucle s'arrêtera si server_running = 0
            perror("recvfrom");
            continue;
        }

        buffer[n] = '\0';
        unsigned long ip_host = ntohl(cliaddr.sin_addr.s_addr);
        char code = buffer[0];

        if (n < 6 || memcmp(buffer + 1, MAGIC, 5) != 0) continue;

        if (code == '1' || code == '2') {
            add_peer(ip_host, buffer + 6);
            if (code == '1') {
                char ack[BUFSIZE];
                build_message_1str(ack, '2', pseudo);
                sendto(sid, ack, 6 + strlen(pseudo) + 1, 0, (struct sockaddr *)&cliaddr, ls);
            }
        } else if (code == '3' && ip_host == LOOPBACK_IP) {
            list_peers();
        } else if (code == '4' && ip_host == LOOPBACK_IP) {
            char *target_pseudo = buffer + 6;
            char *message = target_pseudo + strlen(target_pseudo) + 1;
            for (int i = 0; i < peer_count; i++) {
                if (strcmp(peers[i].pseudo, target_pseudo) == 0) {
                    send_code9_to_ip(sid, peers[i].ip, message);
                    break;
                }
            }
        } else if (code == '5' && ip_host == LOOPBACK_IP) {
            char *message = buffer + 6;
            for (int i = 0; i < peer_count; i++) {
                if (strcmp(peers[i].pseudo, pseudo) != 0) {
                    send_code9_to_ip(sid, peers[i].ip, message);
                }
            }
        } else if (code == '9') {
            printf("\n=> Message recu de %s : %s\n", addrip(ip_host), buffer + 6);
        } else if (code == '0') {
            char *remote_pseudo = buffer + 6;
            for (int i = 0; i < peer_count; i++) {
                if (peers[i].ip == ip_host && strcmp(peers[i].pseudo, remote_pseudo) == 0) {
                    for (int j = i; j < peer_count - 1; j++) peers[j] = peers[j + 1];
                    peer_count--;
                    printf("\n=> %s a quitte le reseau\n", remote_pseudo);
                    break;
                }
            }
        }
    }

    // Sortie propre : Envoi du code 0 (déconnexion)
    memset(buffer, 0, sizeof(buffer));
    build_message_1str(buffer, '0', pseudo);
    sendto(sid, buffer, 6 + strlen(pseudo) + 1, 0, (struct sockaddr *)&bcastaddr, sizeof(bcastaddr));
    TRACE_PRINTF("[TRACE] Serveur arrete, message de deconnexion (code 0) envoye.\n");

    close(sid);
    return 0;
}

static int send_to_local_server(const char *buffer, size_t len) {
    int sid = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sid < 0) return -1;
    struct sockaddr_in servaddr;
    bzero(&servaddr, sizeof(servaddr));
    servaddr.sin_family = AF_INET;
    servaddr.sin_port = htons(PORT);
    inet_pton(AF_INET, LOCAL_IP, &servaddr.sin_addr);
    int res = sendto(sid, buffer, len, 0, (struct sockaddr *)&servaddr, sizeof(servaddr));
    close(sid);
    return res;
}

int creme_send_liste(void) {
    char buffer[BUFSIZE];
    build_message_1str(buffer, '3', "");
    return send_to_local_server(buffer, 7);
}

int creme_send_msg(const char *pseudo, const char *message) {
    char buffer[BUFSIZE];
    build_message_2str(buffer, '4', pseudo, message);
    size_t len = 6 + strlen(pseudo) + 1 + strlen(message) + 1;
    return send_to_local_server(buffer, len);
}

int creme_send_all(const char *message) {
    char buffer[BUFSIZE];
    build_message_1str(buffer, '5', message);
    size_t len = 6 + strlen(message) + 1;
    return send_to_local_server(buffer, len);
}