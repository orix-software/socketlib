#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../../../src/include/sys/socket.h"
// arpa/inet.h i already in cc65
#include <arpa/inet.h>
#include <inetextend.h>

#define BUFFER_SIZE 4096

char buffer[BUFFER_SIZE];


int main() {
    unsigned char sock;
    struct sockaddr_in server;
    int bytes_received;
    const char *request;
    int port;
    unsigned char *byte;

    port = 80;

    // // if (argc != 3) {
    // //     printf("Usage: %s <server_ip> <port>\n", argv[0]);
    // //     return 1;
    // // }

    printf("Create socket\n");

    // Création du socket
    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == -1) {
        printf("Erreur lors de la creation du socket\n");
        return 1;
    }

    if (sock == 255) {
        printf("Socket error, start network\n");
        return 1;
    }

    printf("Socket created %d\n", sock);

    // // Configuration de l'adresse du serveur


    // 142.251.156.119 is the IP address for google.com
    if (inet_aton("142.251.156.119", &server.sin_addr.s_addr) == 0) { 
        printf("invalid ip\n");
    } else {
        printf("valid ip\n");
    }

    server.sin_family = AF_INET;
    server.sin_port = htons(80);

    // Connexion au serveur
    if (connect(sock, (struct sockaddr *)&server, sizeof(server)) != 0) {
        printf("Connection failed!\n");
        return 1;
    }
    printf("Connected\n");

    // Envoyer la requête HTTP
    //http://repo.orix.oric.org/dists/official/tgz/6502/listtgz.txt
    //request = "GET /dists/official/tgz/6502/listtgz.txt HTTP/1.1\r\nHost: repo.orix.oric.org\r\nConnection: close\r\n\r\n";
    request = "GET /index.htm HTTP/1.1\r\nHost: example.com\r\nConnection: close\r\n\r\n";
    if (send(sock, request, strlen(request), 0) == -1) {
        perror("Send failed");
        return 1;
    }

    // Recevoir la réponse HTTP

    while ((bytes_received = recv(sock, buffer, BUFFER_SIZE - 1, 0)) > 0) {
        buffer[bytes_received] = '\0';
        printf("%s", buffer);
    }
    if (bytes_received == -1) {
        perror("Erreur lors de la réception de la réponse");
        return 1;
    }
    return 0;
    // // Fermeture du socket
    socket_close(sock);
}