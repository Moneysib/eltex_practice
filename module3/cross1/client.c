#include <unistd.h>
#include <poll.h>
#include "raw.h"

int main(int argc, char *argv[])
{
    struct in_addr srv;
    inet_aton("127.0.0.1", &srv);
    int sport = argc >= 3 ? parse_port(argv[2]) : DEFAULT_PORT;
    int lport = argc == 4 ? parse_port(argv[3]) : 40000 + getpid() % 20000;

    if (argc > 4 || sport < 0 || lport < 0 || lport == sport ||
        (argc >= 2 && !inet_aton(argv[1], &srv)))
    {
        fprintf(stderr, "Использование:\n  %s [адрес_сервера [порт_сервера [свой_порт]]]\n"
                        "(по умолчанию 127.0.0.1, порт %d, свой порт случайный; нужны права root)\n",
                argv[0], DEFAULT_PORT);
        return 2;
    }
    setup_signals();
    setvbuf(stdin, NULL, _IONBF, 0);

    int sock = socket(AF_INET, SOCK_RAW, IPPROTO_UDP);
    if (sock < 0)
    {
        perror("socket (нужны права root)");
        return 1;
    }
    printf("Эхо-клиент: порт %d -> %s:%d. Ctrl-C или Ctrl-D для выхода\n", lport, inet_ntoa(srv), sport);

    struct pollfd fds[2] = { { 0, POLLIN, 0 }, { sock, POLLIN, 0 } };
    char line[TEXT_LEN], buf[2048];
    int gone = 0;

    while (!stop)
    {
        if (poll(fds, 2, -1) < 0)
        {
            if (errno == EINTR)
                continue;
            perror("poll");
            break;
        }
        if (fds[1].revents)
        {
            struct pkt p;
            int r = recv_udp(sock, buf, sizeof buf, &p);
            if (r < 0 && errno != EINTR && errno != ECONNREFUSED)
            {
                perror("recv");
                break;
            }
            if (r > 0 && p.src.s_addr == srv.s_addr && p.sport == sport && p.dport == lport)
            {
                if (p.len == 0)
                {
                    puts("Сервер завершил работу");
                    gone = 1;
                    break;
                }
                printf("%.*s\n", (int)p.len, p.data);
            }
        }
        if (fds[0].revents)
        {
            if (!fgets(line, sizeof line, stdin))
                break;
            line[strcspn(line, "\n")] = '\0';
            if (line[0] && send_udp(sock, srv, lport, sport, line, strlen(line)) < 0)
                break;
        }
    }

    if (!gone)
        send_udp(sock, srv, lport, sport, "", 0);
    if (stop)
        puts("Завершение по сигналу");
    close(sock);
    return 0;
}