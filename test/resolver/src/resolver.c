#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../../src/include/sys/socket.h"
#include <arpa/inet.h>
#include "inetextend.h"

#include <stdint.h>

/* DNS server (Orange) */
#define DNS_SERVER "80.10.246.129"
#define DNS_PORT   53

int build_dns_query(const char *hostname, unsigned char *buffer, int max_len) {
    /* 1. Déclarations obligatoires au tout début de la fonction (C89 / cc65) */
    int cursor;
    const char *src;
    const char *dot;
    int len;

    /* 2. En-tête DNS (12 octets) */
    buffer[0] = 0xAB;
    buffer[1] = 0xCD; /* ID */
    buffer[2] = 0x01;
    buffer[3] = 0x00; /* Flags (RD = 1) */
    buffer[4] = 0x00;
    buffer[5] = 0x01; /* QDCOUNT = 1 */
    buffer[6] = 0x00;
    buffer[7] = 0x00; /* ANCOUNT = 0 */
    buffer[8] = 0x00;
    buffer[9] = 0x00; /* NSCOUNT = 0 */
    buffer[10] = 0x00;
    buffer[11] = 0x00; /* ARCOUNT = 0 */

    cursor = 12;
    src = hostname;

    /* 3. Section Question : Encodage dynamique du hostname */
    while (*src) {
        dot = strchr(src, '.');
        if (dot != 0) {
            len = (int)(dot - src);
        } else {
            len = (int)strlen(src);
        }

        if (cursor + len + 1 >= max_len) {
            return -1;
        }

        buffer[cursor++] = (unsigned char)len;
        memcpy(&buffer[cursor], src, (size_t)len);
        cursor += len;

        if (dot == 0) {
            break;
        }
        src = dot + 1;
    }
    buffer[cursor++] = 0x00; /* Octet nul final */

    /* 4. QTYPE (A) et QCLASS (IN) */
    if (cursor + 4 >= max_len) {
        return -1;
    }
    buffer[cursor++] = 0x00;
    buffer[cursor++] = 0x01; /* QTYPE : A */
    buffer[cursor++] = 0x00;
    buffer[cursor++] = 0x01; /* QCLASS : IN */

    return cursor; /* Retourne la taille totale de la trame prête à l'envoi */
}

unsigned char dns_buffer[256];
unsigned char response_buffer[512];

/* Skip a (possibly compressed) DNS name, returns the new position */
static int skip_dns_name(const unsigned char *buf, int pos, int len) {
    while (pos < len) {
        if (buf[pos] == 0) {
            return pos + 1;
        }
        if ((buf[pos] & 0xC0) == 0xC0) {
            return pos + 2; /* Compression pointer */
        }
        pos += buf[pos] + 1;
    }
    return len;
}

/* Display a (possibly compressed) DNS name starting at pos */
static void print_dns_name(const unsigned char *buf, int pos, int len) {
    unsigned char label_len;
    unsigned char jumps;
    unsigned char first;
    unsigned char k;

    jumps = 0;
    first = 1;

    while (pos < len) {
        label_len = buf[pos];

        if (label_len == 0) {
            break; /* End of name */
        }

        if ((label_len & 0xC0) == 0xC0) {
            /* Compression pointer : 14 bits offset from the start of the packet */
            if (pos + 1 >= len || ++jumps > 16) {
                printf("<bad name>");
                return;
            }
            pos = ((label_len & 0x3F) << 8) | buf[pos + 1];
            continue;
        }

        if (pos + 1 + label_len > len) {
            printf("<bad name>");
            return;
        }

        if (!first) {
            putchar('.');
        }
        first = 0;

        for (k = 1; k <= label_len; k++) {
            putchar(buf[pos + k]);
        }
        pos += label_len + 1;
    }
}

/* Parse the DNS response and display IPv4 addresses (A records) */
static int parse_dns_response(const unsigned char *buf, int len) {
    int pos;
    int name_pos;
    unsigned int qdcount, ancount, i;
    unsigned int type, rdlength;
    int found;

    if (len < 12) {
        printf("DNS response too short (%d)\n", len);
        return -1;
    }

    if (buf[0] != 0xAB || buf[1] != 0xCD) {
        printf("Bad DNS id\n");
        return -1;
    }

    if ((buf[3] & 0x0F) != 0) {
        printf("DNS error, rcode : %d\n", buf[3] & 0x0F);
        return -1;
    }

    qdcount = (buf[4] << 8) | buf[5];
    ancount = (buf[6] << 8) | buf[7];
    printf("Answers : %u\n", ancount);

    pos = 12;
    /* Skip questions */
    for (i = 0; i < qdcount; i++) {
        pos = skip_dns_name(buf, pos, len);
        pos += 4; /* QTYPE + QCLASS */
    }

    found = 0;
    for (i = 0; i < ancount && pos < len; i++) {
        name_pos = pos; /* Owner name of the record */
        pos = skip_dns_name(buf, pos, len);
        if (pos + 10 > len) {
            break;
        }
        type = (buf[pos] << 8) | buf[pos + 1];
        rdlength = (buf[pos + 8] << 8) | buf[pos + 9];
        pos += 10; /* TYPE, CLASS, TTL, RDLENGTH */

        if (pos + (int)rdlength > len) {
            break;
        }

        if (type == 1 && rdlength == 4) {
            printf("  IPv4: %d.%d.%d.%d\n", buf[pos], buf[pos + 1], buf[pos + 2], buf[pos + 3]);
            found++;
        } else if (type == 5) {
            printf("  CNAME: ");
            print_dns_name(buf, name_pos, len);
            printf(" -> ");
            print_dns_name(buf, pos, len);
            printf("\n");
        }
        pos += rdlength;
    }

    if (found == 0) {
        printf("No IPv4 address found\n");
        return -1;
    }
    return 0;
}

int resolve_hostname(const char *hostname) {
    unsigned char sock;
    struct sockaddr_in server;
    unsigned int bytes_received;
    int packet_len;

    printf("Resolving %s with %s\n", hostname, DNS_SERVER);

    /* Création du socket UDP */
    sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock == 255) {
        printf("Socket error, start network\n");
        return 1;
    }

    printf("Socket created %d\n", sock);

    if (inet_aton(DNS_SERVER, (unsigned long *)&server.sin_addr.s_addr) == 0) {
        printf("invalid ip\n");
        return 1;
    }

    server.sin_family = AF_INET;
    server.sin_port = htons(DNS_PORT);

    /* UDP : connect only sets the destination ip/port */
    if (connect(sock, (struct sockaddr *)&server, sizeof(server)) != 0) {
        printf("Connection failed!\n");
        socket_close(sock);
        return 1;
    }

    packet_len = build_dns_query(hostname, dns_buffer, sizeof(dns_buffer));
    if (packet_len < 0) {
        printf("Hostname too long\n");
        socket_close(sock);
        return 1;
    }
    printf("DNS query built, length: %d\n", packet_len);

    /* Envoi de la requête : send returns 0 (A) on success, $FF on error (X is not set) */
    if ((send(sock, dns_buffer, packet_len, 0) & 0xFF) != 0) {
        printf("Error sending data\n");
        socket_close(sock);
        return 1;
    }

    /* Réception de la réponse */
    bytes_received = recv(sock, response_buffer, sizeof(response_buffer), 0);
    socket_close(sock);

    if (bytes_received == 0 || bytes_received > sizeof(response_buffer)) {
        printf("Error receiving data\n");
        return 1;
    }

    printf("Received %u bytes\n", bytes_received);

    return parse_dns_response(response_buffer, bytes_received);
}

int main() {
    const char *domain = "www.tf1.fr";
    /* Useless instruction : workaround for kernel bug when relocbin truncates the reloc table */
    __asm__("nop");
    resolve_hostname(domain);
    return 0;
}
