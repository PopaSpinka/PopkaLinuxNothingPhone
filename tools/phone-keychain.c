// macOS login keychain. Never return the password to the caller, even on stdout.
#include <Security/Security.h>
#include <readpassphrase.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <unistd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pwd.h>

static const char service[] = "Naomi Nothing Phone sudo (nothing.local)";
static const char *account;

static int remote(const char *host, const char *command, const void *bytes, size_t size) {
    int fd[2], status;
    if (pipe(fd)) return 1;
    pid_t pid = fork();
    if (pid == -1) return 1;
    if (!pid) {
        close(fd[1]);
        if (dup2(fd[0], STDIN_FILENO) < 0) _exit(1);
        if (fd[0] != STDIN_FILENO) close(fd[0]);
        execl("/usr/bin/ssh", "ssh", "-F", "/dev/null", "-T", "-oBatchMode=yes",
              "-oConnectTimeout=8", "-oHostKeyAlias=nothing.local", "-oHostKeyAlgorithms=ssh-ed25519",
              "-oStrictHostKeyChecking=yes", "-oUpdateHostKeys=no", "-l", account, "--", host, command, NULL);
        _exit(127);
    }
    signal(SIGPIPE, SIG_IGN);
    close(fd[0]);
    if (write(fd[1], bytes, size) == (ssize_t)size) (void)write(fd[1], "\n", 1);
    close(fd[1]);
    while (waitpid(pid, &status, 0) < 0) if (errno != EINTR) return 1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

int main(int argc, char **argv) {
    struct passwd *pw = getpwuid(getuid());
    if (!pw) return 1;
    account = strdup(pw->pw_name);
    if (!account) return 1;
    struct rlimit lim = {0,0};
    setrlimit(RLIMIT_CORE, &lim);
    if (argc < 3 || !*argv[2] || strspn(argv[2], "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.:-") != strlen(argv[2])) return 2;
    int save = !strcmp(argv[1], "save"), forget = !strcmp(argv[1], "forget");
    int exists = !strcmp(argv[1], "exists");
    if (!save && !forget && !exists && (strcmp(argv[1], "run") || argc != 4)) return 2;
    SecKeychainItemRef item = NULL;
    void *secret = NULL;
    UInt32 length = 0;
    int readSecret = !save && !forget && !exists;
    OSStatus err = SecKeychainFindGenericPassword(NULL, sizeof(service)-1, service, strlen(account),
        account, readSecret ? &length : NULL, readSecret ? &secret : NULL, &item);
    if (err == errSecItemNotFound && !save) return 3;
    if (err && err != errSecItemNotFound) goto fail;
    if (exists) return 0;
    if (forget) {
        err = SecKeychainItemDelete(item);
    } else if (save) {
        char buf[1024];
        if (!readpassphrase("Пароль sudo Nothing Phone (ввод скрыт): ", buf, sizeof(buf), RPP_REQUIRE_TTY) || !buf[0]) return 1;
        size_t n = strlen(buf);
        int result = remote(argv[2], "/usr/sbin/sudo -k -S -p '' -- /usr/bin/true", buf, n);
        if (!result) {
            err = item ? SecKeychainItemModifyAttributesAndData(item, NULL, n, buf)
                       : SecKeychainAddGenericPassword(NULL, sizeof(service)-1, service, strlen(account), account, n, buf, NULL);
        }
        memset_s(buf, sizeof(buf), 0, sizeof(buf));
        if (result) { fputs("Проверка не прошла. Пароль не сохранён.\n", stderr); return 1; }
        if (!err) puts("Пароль проверен и сохранён в связке ключей Mac.");
    } else {
        char *cmd = NULL;
        // Keep remote shell syntax inside the authenticated command. Its stdin is closed.
        char *quoted = calloc(4 * strlen(argv[3]) + 1, 1);
        if (!quoted) return 1;
        char *out = quoted;
        for (const char *in = argv[3]; *in; in++) {
            if (*in == 39) { *out++ = 39; *out++ = 92; *out++ = 39; }
            *out++ = *in;
        }
        if (asprintf(&cmd, "/usr/sbin/sudo -k -S -p '' -- /bin/sh -c 'exec </dev/null; %s'", quoted) < 0) return 1;
        free(quoted);
        int result = remote(argv[2], cmd, secret, length);
        memset_s(secret, length, 0, length);
        SecKeychainItemFreeContent(NULL, secret);
        free(cmd);
        return result;
    }
    if (!err) return 0;
fail:
    fprintf(stderr, "Ошибка связки ключей macOS (%d).\n", (int)err);
    return 1;
}
