#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>

#define N_ITERS 10
#define HELLO_MSG "hello"
#define WAKE_MSG  "wake"
#define BUF_SIZE  32

typedef enum { READY, SLEEP } State;

typedef struct {
    int sockfd;
    struct sockaddr_un self;
    struct sockaddr_un peer;
    socklen_t peer_len;
} Sync;

void safe_unlink(const char *path) {
    if (unlink(path) < 0 && errno != ENOENT) {
        perror("unlink");
    }
}

int sync_send(Sync *s, const char *msg) {
    return sendto(s->sockfd, msg, strlen(msg), 0,
                  (struct sockaddr *) &s->peer, s->peer_len);
}

int sync_init(Sync *s, pid_t peer_pid) {
    memset(s, 0, sizeof(*s));

    s->sockfd = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (s->sockfd < 0) return -1;

    // self
    memset(&s->self, 0, sizeof(s->self));
    s->self.sun_family = AF_UNIX;
    snprintf(s->self.sun_path, sizeof(s->self.sun_path),
             "/tmp/pingpong_%d.sock", getpid());

    safe_unlink(s->self.sun_path);

    if (bind(s->sockfd, (struct sockaddr *)&s->self,
             sizeof(s->self)) < 0)
        return -1;

    // peer
    memset(&s->peer, 0, sizeof(s->peer));
    s->peer.sun_family = AF_UNIX;
    snprintf(s->peer.sun_path, sizeof(s->peer.sun_path),
             "/tmp/pingpong_%d.sock", peer_pid);
    s->peer_len = sizeof(s->peer);

    char buf[BUF_SIZE];
    int got_hello = 0;

    while (!got_hello) {
        usleep(10000);

        sync_send(s, HELLO_MSG);

        struct sockaddr_un from = {0};
        socklen_t fl = sizeof(from);

        ssize_t n = recvfrom(s->sockfd, buf, BUF_SIZE,
                             MSG_DONTWAIT,
                             (struct sockaddr*) &from, &fl);
        if (n > 0 && strncmp(buf, HELLO_MSG, n) == 0) {
            got_hello = 1;
        }
    }

    return 0;
}

int sync_wait(Sync *s) {
    char buf[BUF_SIZE];
    for (;;) {
        struct sockaddr_un from = {0};
        socklen_t fl = sizeof(from);
        ssize_t n = recvfrom(s->sockfd, buf, BUF_SIZE, 0,
                             (struct sockaddr*) &from, &fl);
        if (n > 0 && strncmp(buf, WAKE_MSG, n) == 0)
            return 0;
    }
}

int sync_signal(Sync *s) {
    return sync_send(s, WAKE_MSG);
}

void sync_destroy(Sync *s) {
    close(s->sockfd);
    safe_unlink(s->self.sun_path);
}

void act(pid_t other_pid) {
    pid_t self = getpid();
    Sync sync;

    State state = (other_pid < self) ? READY : SLEEP;

    sync_init(&sync, other_pid);

    for (int i = 0; i < N_ITERS; i++) {
        if (state == READY) {
            printf("Process %d: READY → SLEEP (send)\n", self);
            fflush(stdout);
            sync_signal(&sync);
            state = SLEEP;
            sleep(1);
        } else {
            sync_wait(&sync);
            printf("Process %d: SLEEP → READY (received)\n", self);
            fflush(stdout);
            state = READY;
        }
    }

    sync_destroy(&sync);
}


int main() {
    printf("Ping-Pong Multivibrator (1 file, 2 processes, UNIX sockets)\n");

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        exit(1);
    }

    if (pid == 0) {
        act(getppid());
    } else {
        act(pid);
        wait(NULL);
    }

    return 0;
}
