#include <errno.h>
#include <unistd.h>
#include <poll.h>
#include <sys/socket.h>
#include "proto.h"

static int send_frame(int sock, char type, const char *name, const void *data, size_t len)
{
    size_t total = sizeof(struct hdr) + len;
    char *buf = malloc(total);
    if (!buf)
        return -1;
    fill_hdr((struct hdr *)buf, type, name, len);
    memcpy(buf + sizeof(struct hdr), data, len);

    int rc = 0;
    for (size_t off = 0; off < total && rc == 0;)
    {
        ssize_t n = send(sock, buf + off, total - off, MSG_NOSIGNAL);
        if (n >= 0)
            off += n;
        else if (errno != EINTR)
        {
            perror("send");
            rc = -1;
        }
    }
    free(buf);
    return rc;
}

static int send_file(int sock, const char *name, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
    {
        perror(path);
        return 0;
    }
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    size_t nl = strlen(base) + 1;
    char *buf = malloc(MAX_PAYLOAD + 1);
    int rc = 0;

    if (!buf)
        rc = -1;
    else
    {
        memcpy(buf, base, nl);
        size_t n = fread(buf + nl, 1, MAX_PAYLOAD + 1 - nl, f);
        if (ferror(f) || !base[0])
            fprintf(stderr, "%s: не удалось прочитать файл\n", path);
        else if (nl + n > MAX_PAYLOAD)
            fprintf(stderr, "%s: файл слишком большой (максимум %d байт)\n", path, MAX_PAYLOAD);
        else
            rc = send_frame(sock, MSG_FILE, name, buf, nl + n);
    }
    free(buf);
    fclose(f);
    return rc;
}

static void save_file(const struct hdr *h, const char *p, size_t len)
{
    const char *sep = memchr(p, '\0', len);
    if (!sep || sep == p || memchr(p, '/', sep - p))
    {
        puts("*** Получен файл с некорректным именем");
        return;
    }
    char path[512];
    snprintf(path, sizeof path, "%.*s_%s", NAME_LEN, h->name, p);
    size_t size = len - (sep + 1 - p);

    FILE *f = fopen(path, "wb");
    if (f && fwrite(sep + 1, 1, size, f) == size)
        printf("*** %.*s прислал файл %s (%zu байт)\n", NAME_LEN, h->name, path, size);
    else
        perror(path);
    if (f)
        fclose(f);
}

static void show(const struct hdr *h, const char *p, size_t len)
{
    switch (h->type)
    {
    case MSG_JOIN:
        printf("*** %.*s появился в сети\n", NAME_LEN, h->name);
        break;
    case MSG_LEAVE:
        printf("*** %.*s вышел из сети\n", NAME_LEN, h->name);
        break;
    case MSG_TEXT:
        printf("%.*s: %.*s\n", NAME_LEN, h->name, (int)len, p);
        break;
    case MSG_FILE:
        save_file(h, p, len);
        break;
    }
}

int main(int argc, char *argv[])
{
    struct sockaddr_in srv = { .sin_family = AF_INET };
    inet_aton("127.0.0.1", &srv.sin_addr);
    int port = argc == 4 ? parse_port(argv[3]) : DEFAULT_PORT;

    if (argc < 2 || argc > 4 || port < 0 || !valid_name(argv[1]) ||
        (argc >= 3 && !inet_aton(argv[2], &srv.sin_addr)))
    {
        fprintf(stderr, "Использование:\n  %s имя [адрес_сервера [порт]]\n"
                        "(имя: до %d символов без пробелов и '/'; по умолчанию 127.0.0.1, порт %d)\n",
                argv[0], NAME_LEN - 1, DEFAULT_PORT);
        return 2;
    }
    const char *name = argv[1];
    srv.sin_port = htons(port);
    setup_signals();
    setvbuf(stdin, NULL, _IONBF, 0);

    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0 || connect(sock, (struct sockaddr *)&srv, sizeof srv) < 0)
    {
        perror("socket/connect");
        return 1;
    }
    if (send_frame(sock, MSG_JOIN, name, "", 0) < 0)
        return 1;
    printf("Чат: %s, сервер %s:%d. Файл: /file путь. Ctrl-C или Ctrl-D для выхода\n",
           name, inet_ntoa(srv.sin_addr), port);

    struct pollfd fds[2] = { { 0, POLLIN, 0 }, { sock, POLLIN, 0 } };
    static char in[FRAME_MAX];
    size_t inlen = 0, sz = 0;
    char line[TEXT_LEN];
    int rc = 0;

    while (!stop && rc == 0)
    {
        if (poll(fds, 2, -1) < 0)
        {
            if (errno != EINTR)
                perror("poll"), rc = 1;
            continue;
        }
        if (fds[1].revents)
        {
            ssize_t n = recv(sock, in + inlen, sizeof in - inlen, 0);
            if (n <= 0)
            {
                fputs("Соединение с сервером закрыто\n", stderr);
                rc = 1;
                break;
            }
            inlen += n;
            while ((sz = frame_size(in, inlen)) != 0 && sz != BAD)
            {
                show((struct hdr *)in, in + sizeof(struct hdr), sz - sizeof(struct hdr));
                memmove(in, in + sz, inlen -= sz);
            }
            if (sz == BAD)
            {
                fputs("Ошибка протокола\n", stderr);
                rc = 1;
                break;
            }
        }
        if (fds[0].revents)
        {
            if (!fgets(line, sizeof line, stdin))
                break;
            line[strcspn(line, "\n")] = '\0';
            if (!line[0])
                continue;
            if (strncmp(line, "/file ", 6) == 0)
                rc = send_file(sock, name, line + 6);
            else
                rc = send_frame(sock, MSG_TEXT, name, line, strlen(line));
        }
    }

    if (stop)
        puts("Завершение по сигналу");
    close(sock);
    return rc ? 1 : 0;
}