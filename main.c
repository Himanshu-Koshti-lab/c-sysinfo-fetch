#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <pwd.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysinfo.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

#define MAX_INFO_LINES 32
#define LOGO_WIDTH     40

static const char *colorReset  = "\033[0m";
static const char *colorLabel  = "\033[1;32m";
static const char *colorLogo   = "\033[38;5;208m";

static char *infoLines[MAX_INFO_LINES];
static int infoCount = 0;

static char osId[64] = "";
static char osIdLike[128] = "";

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

/* Adds a "Label: value" line. The line is sized to fit, so long values
 * are never truncated. */
static void addInfo(const char *label, const char *value) {
    if (infoCount >= MAX_INFO_LINES || !value || !*value) return;

    const char *fmt = "%s%-10s%s: %s";
    int len = snprintf(NULL, 0, fmt, colorLabel, label, colorReset, value);
    if (len < 0) return;

    char *line = malloc((size_t)len + 1);
    if (!line) return;
    snprintf(line, (size_t)len + 1, fmt, colorLabel, label, colorReset, value);
    infoLines[infoCount++] = line;
}

static void trimNewline(char *s) {
    s[strcspn(s, "\r\n")] = '\0';
}

/* Reads the first line of a file into buf. Returns 0 on success. */
static int readFirstLine(const char *path, char *buf, size_t size) {
    FILE *fp = fopen(path, "r");
    if (!fp) return -1;
    int ok = fgets(buf, (int)size, fp) != NULL;
    fclose(fp);
    if (!ok) return -1;
    trimNewline(buf);
    return 0;
}

/* Runs a program directly (no shell) with stdin and stderr pointed at
 * /dev/null, so a missing tool fails silently instead of printing
 * "command not found". Returns a stream of its stdout, or NULL. */
static FILE *spawn(char *const argv[], pid_t *pidOut) {
    int fds[2];
    if (pipe(fds) != 0) return NULL;

    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return NULL;
    }

    if (pid == 0) {
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            dup2(devnull, STDERR_FILENO);
        }
        dup2(fds[1], STDOUT_FILENO);
        close(fds[0]);
        close(fds[1]);
        execvp(argv[0], argv);
        _exit(127);
    }

    close(fds[1]);
    FILE *fp = fdopen(fds[0], "r");
    if (!fp) {
        close(fds[0]);
        waitpid(pid, NULL, 0);
        return NULL;
    }
    *pidOut = pid;
    return fp;
}

/* Closes a spawned program's stream; returns 1 if it exited with 0. */
static int finish(FILE *fp, pid_t pid) {
    int status = 0;
    fclose(fp);
    if (waitpid(pid, &status, 0) < 0) return 0;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

/* Runs a program and returns its first output line in buf. */
static int runFirstLine(char *const argv[], char *buf, size_t size) {
    pid_t pid;
    FILE *fp = spawn(argv, &pid);
    if (!fp) return -1;

    buf[0] = '\0';
    if (fgets(buf, (int)size, fp)) trimNewline(buf);

    /* Drain the rest so the program can exit cleanly. */
    char discard[256];
    while (fgets(discard, sizeof(discard), fp)) {}

    int ok = finish(fp, pid);
    return (ok && buf[0]) ? 0 : -1;
}

/* Runs a program and counts its output lines; -1 if it failed. */
static int runCountLines(char *const argv[]) {
    pid_t pid;
    FILE *fp = spawn(argv, &pid);
    if (!fp) return -1;

    int lines = 0, c;
    while ((c = fgetc(fp)) != EOF)
        if (c == '\n') lines++;

    return finish(fp, pid) ? lines : -1;
}

/* Counts entries in a directory (subdirectories only if dirsOnly). */
static int countDirEntries(const char *path, int dirsOnly) {
    DIR *dir = opendir(path);
    if (!dir) return 0;

    int count = 0;
    struct dirent *ent;
    while ((ent = readdir(dir))) {
        if (ent->d_name[0] == '.') continue;
        if (dirsOnly) {
            char full[4096];
            struct stat st;
            snprintf(full, sizeof(full), "%s/%s", path, ent->d_name);
            if (stat(full, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        }
        count++;
    }
    closedir(dir);
    return count;
}

/* Copies an /etc/os-release value, stripping surrounding quotes. */
static void osReleaseValue(const char *line, char *out, size_t size) {
    const char *val = strchr(line, '=');
    if (!val) return;
    val++;
    if (*val == '"' || *val == '\'') val++;
    snprintf(out, size, "%s", val);
    out[strcspn(out, "\"'\r\n")] = '\0';
}

static void appendPart(char *buf, size_t size, const char *fmt, ...) {
    size_t len = strlen(buf);
    if (len >= size) return;
    if (len > 0) {
        snprintf(buf + len, size - len, ", ");
        len = strlen(buf);
    }
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf + len, size - len, fmt, ap);
    va_end(ap);
}

/* ------------------------------------------------------------------ */
/* Fetchers                                                            */
/* ------------------------------------------------------------------ */

static void fetchOS(void) {
    FILE *fp = fopen("/etc/os-release", "r");
    if (!fp) return;

    char line[256], pretty[256] = "";
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "PRETTY_NAME=", 12) == 0)
            osReleaseValue(line, pretty, sizeof(pretty));
        else if (strncmp(line, "ID=", 3) == 0)
            osReleaseValue(line, osId, sizeof(osId));
        else if (strncmp(line, "ID_LIKE=", 8) == 0)
            osReleaseValue(line, osIdLike, sizeof(osIdLike));
    }
    fclose(fp);
    addInfo("OS", pretty);
}

static void fetchHostname(void) {
    char host[256];
    if (gethostname(host, sizeof(host)) == 0) {
        host[sizeof(host) - 1] = '\0';
        addInfo("Host", host);
    }
}

static void fetchKernel(void) {
    struct utsname sys;
    if (uname(&sys) == 0) addInfo("Kernel", sys.release);
}

static void fetchUptime(void) {
    struct sysinfo info;
    if (sysinfo(&info) != 0) return;

    long uptime = info.uptime;
    long days = uptime / 86400;
    long hours = (uptime % 86400) / 3600;
    long mins = (uptime % 3600) / 60;

    char buf[64] = "";
    if (days > 0) appendPart(buf, sizeof(buf), "%ld day%s", days, days == 1 ? "" : "s");
    if (hours > 0) appendPart(buf, sizeof(buf), "%ld hour%s", hours, hours == 1 ? "" : "s");
    appendPart(buf, sizeof(buf), "%ld min%s", mins, mins == 1 ? "" : "s");
    addInfo("Uptime", buf);
}

/* dpkg: count packages whose status is fully "installed" (skips
 * removed-but-configured "config-files" entries and header lines). */
static int countDpkg(void) {
    FILE *fp = fopen("/var/lib/dpkg/status", "r");
    if (!fp) return 0;
    int count = 0;
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "Status:", 7) == 0 && strstr(line, " ok installed"))
            count++;
    }
    fclose(fp);
    return count;
}

/* apk (Alpine): one "P:" line per installed package. */
static int countApk(void) {
    FILE *fp = fopen("/lib/apk/db/installed", "r");
    if (!fp) return 0;
    int count = 0;
    char line[512];
    while (fgets(line, sizeof(line), fp))
        if (strncmp(line, "P:", 2) == 0) count++;
    fclose(fp);
    return count;
}

static int countFlatpak(void) {
    int count = countDirEntries("/var/lib/flatpak/app", 1);
    const char *home = getenv("HOME");
    if (home) {
        char path[4096];
        snprintf(path, sizeof(path), "%s/.local/share/flatpak/app", home);
        count += countDirEntries(path, 1);
    }
    return count;
}

static void fetchPackages(void) {
    char buf[256] = "";
    int n;

    if ((n = countDpkg()) > 0) appendPart(buf, sizeof(buf), "%d (dpkg)", n);
    if ((n = countDirEntries("/var/lib/pacman/local", 1)) > 0)
        appendPart(buf, sizeof(buf), "%d (pacman)", n);
    if ((n = countApk()) > 0) appendPart(buf, sizeof(buf), "%d (apk)", n);

    if (access("/var/lib/rpm", F_OK) == 0) {
        char *rpm[] = {"rpm", "-qa", NULL};
        if ((n = runCountLines(rpm)) > 0) appendPart(buf, sizeof(buf), "%d (rpm)", n);
    }

    if (access("/var/lib/snapd", F_OK) == 0) {
        char *snap[] = {"snap", "list", NULL};
        n = runCountLines(snap);
        if (n > 1) appendPart(buf, sizeof(buf), "%d (snap)", n - 1); /* minus header */
    }

    if ((n = countFlatpak()) > 0) appendPart(buf, sizeof(buf), "%d (flatpak)", n);

    addInfo("Packages", buf);
}

/* Reports the user's actual shell ($SHELL, or the passwd entry) and its
 * version, e.g. "zsh 5.9" or "bash 5.2.21". */
static void fetchShell(void) {
    const char *path = getenv("SHELL");
    if (!path || !*path) {
        struct passwd *pw = getpwuid(getuid());
        if (pw) path = pw->pw_shell;
    }
    if (!path || !*path) return;

    const char *name = strrchr(path, '/');
    name = name ? name + 1 : path;

    char out[256];
    char version[64] = "";
    char *argv[] = {(char *)path, "--version", NULL};
    if (runFirstLine(argv, out, sizeof(out)) == 0) {
        /* First token that starts with a digit, cut at the first
         * character that isn't part of a dotted version number. */
        for (char *tok = strtok(out, " ,\t"); tok; tok = strtok(NULL, " ,\t")) {
            if (isdigit((unsigned char)*tok)) {
                tok[strspn(tok, "0123456789.")] = '\0';
                snprintf(version, sizeof(version), "%s", tok);
                break;
            }
        }
    }

    char buf[128];
    if (version[0])
        snprintf(buf, sizeof(buf), "%s %s", name, version);
    else
        snprintf(buf, sizeof(buf), "%s", name);
    addInfo("Shell", buf);
}

static int isConnectorName(const struct dirent *ent) {
    return strncmp(ent->d_name, "card", 4) == 0 && strchr(ent->d_name, '-') != NULL;
}

/* Reads the preferred mode of every connected display from the kernel's
 * DRM interface. Works on both X11 and Wayland with no extra tools. */
static void fetchResolution(void) {
    char buf[256] = "";
    struct dirent **ents;
    int n = scandir("/sys/class/drm", &ents, isConnectorName, alphasort);

    for (int i = 0; i < n; i++) {
        char path[512], status[32], mode[64];
        snprintf(path, sizeof(path), "/sys/class/drm/%s/status", ents[i]->d_name);
        if (readFirstLine(path, status, sizeof(status)) == 0 &&
            strcmp(status, "connected") == 0) {
            snprintf(path, sizeof(path), "/sys/class/drm/%s/modes", ents[i]->d_name);
            if (readFirstLine(path, mode, sizeof(mode)) == 0 && mode[0])
                appendPart(buf, sizeof(buf), "%s", mode);
        }
        free(ents[i]);
    }
    if (n >= 0) free(ents);

    /* Fallback for systems without DRM connectors (e.g. some VMs). */
    if (!buf[0] && getenv("DISPLAY")) {
        char *argv[] = {"xdpyinfo", NULL};
        pid_t pid;
        FILE *fp = spawn(argv, &pid);
        if (fp) {
            char line[256];
            while (fgets(line, sizeof(line), fp)) {
                char *dim = strstr(line, "dimensions:");
                if (dim && !buf[0]) {
                    dim += strlen("dimensions:");
                    while (*dim == ' ') dim++;
                    dim[strcspn(dim, " \n")] = '\0';
                    snprintf(buf, sizeof(buf), "%s", dim);
                }
            }
            finish(fp, pid);
        }
    }

    addInfo("Resolution", buf);
}

static void fetchDE(void) {
    addInfo("DE", getenv("XDG_CURRENT_DESKTOP"));
}

/* Known window managers / compositors: process name -> display name.
 * Ordered so a full compositor wins over a helper process. */
static const struct { const char *proc; const char *name; } knownWMs[] = {
    {"Hyprland", "Hyprland"},       {"sway", "Sway"},
    {"niri", "niri"},               {"river", "river"},
    {"labwc", "labwc"},             {"wayfire", "Wayfire"},
    {"hikari", "hikari"},           {"weston", "Weston"},
    {"kwin_wayland", "KWin"},       {"kwin_x11", "KWin"},
    {"gnome-shell", "Mutter"},      {"mutter", "Mutter"},
    {"muffin", "Muffin"},           {"cinnamon", "Muffin"},
    {"marco", "Marco"},             {"xfwm4", "Xfwm4"},
    {"openbox", "Openbox"},         {"i3", "i3"},
    {"bspwm", "bspwm"},             {"dwm", "dwm"},
    {"awesome", "awesome"},         {"herbstluftwm", "herbstluftwm"},
    {"fluxbox", "Fluxbox"},         {"icewm", "IceWM"},
    {"xmonad", "xmonad"},           {"spectrwm", "spectrwm"},
    {"qtile", "Qtile"},             {"enlightenment", "Enlightenment"},
};
#define KNOWN_WM_COUNT (sizeof(knownWMs) / sizeof(knownWMs[0]))

/* Finds the running WM by scanning process names in /proc, so it works
 * on Wayland and without wmctrl. Falls back to wmctrl on X11. */
static void fetchWM(void) {
    int found[KNOWN_WM_COUNT] = {0};

    DIR *proc = opendir("/proc");
    if (proc) {
        struct dirent *ent;
        while ((ent = readdir(proc))) {
            if (!isdigit((unsigned char)ent->d_name[0])) continue;
            char path[300], comm[64];
            snprintf(path, sizeof(path), "/proc/%s/comm", ent->d_name);
            if (readFirstLine(path, comm, sizeof(comm)) != 0) continue;
            for (size_t i = 0; i < KNOWN_WM_COUNT; i++) {
                /* comm is cut at 15 chars; xmonad's binary has a suffix. */
                if (strcmp(comm, knownWMs[i].proc) == 0 ||
                    (strcmp(knownWMs[i].proc, "xmonad") == 0 &&
                     strncmp(comm, "xmonad", 6) == 0))
                    found[i] = 1;
            }
        }
        closedir(proc);
    }

    for (size_t i = 0; i < KNOWN_WM_COUNT; i++) {
        if (found[i]) {
            addInfo("WM", knownWMs[i].name);
            return;
        }
    }

    if (getenv("DISPLAY")) {
        char *argv[] = {"wmctrl", "-m", NULL};
        pid_t pid;
        FILE *fp = spawn(argv, &pid);
        if (fp) {
            char line[256], name[256] = "";
            while (fgets(line, sizeof(line), fp)) {
                if (strncmp(line, "Name:", 5) == 0 && !name[0]) {
                    char *v = line + 5;
                    while (*v == ' ' || *v == '\t') v++;
                    trimNewline(v);
                    snprintf(name, sizeof(name), "%s", v);
                }
            }
            finish(fp, pid);
            addInfo("WM", name);
        }
    }
}

static void fetchTerminal(void) {
    const char *val = getenv("TERM_PROGRAM");
    if (!val) val = getenv("TERM");
    addInfo("Terminal", val);
}

static void fetchCPU(void) {
    FILE *fp = fopen("/proc/cpuinfo", "r");
    if (!fp) return;

    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "model name", 10) == 0) {
            char *cpu = strchr(line, ':');
            if (cpu) {
                cpu++;
                while (*cpu == ' ' || *cpu == '\t') cpu++;
                trimNewline(cpu);
                addInfo("CPU", cpu);
                break;
            }
        }
    }
    fclose(fp);
}

/* Lists every GPU: lspci shows integrated and discrete GPUs as
 * "VGA compatible controller", "3D controller" or "Display controller". */
static void fetchGPU(void) {
    static const char *classes[] = {
        " VGA compatible controller: ", " 3D controller: ", " Display controller: ",
    };

    char *argv[] = {"lspci", NULL};
    pid_t pid;
    FILE *fp = spawn(argv, &pid);
    if (!fp) return;

    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        for (size_t i = 0; i < sizeof(classes) / sizeof(classes[0]); i++) {
            char *gpu = strstr(line, classes[i]);
            if (!gpu) continue;
            gpu += strlen(classes[i]);
            trimNewline(gpu);
            char *rev = strstr(gpu, " (rev ");
            if (rev) *rev = '\0';
            addInfo("GPU", gpu);
            break;
        }
    }
    finish(fp, pid);
}

/* Used memory = MemTotal - MemAvailable, the same figure as the "used"
 * column of `free`, so the disk cache is not counted as used. */
static void fetchMemory(void) {
    long totalKb = -1, availKb = -1;

    FILE *fp = fopen("/proc/meminfo", "r");
    if (fp) {
        char line[256];
        while (fgets(line, sizeof(line), fp)) {
            sscanf(line, "MemTotal: %ld kB", &totalKb);
            sscanf(line, "MemAvailable: %ld kB", &availKb);
        }
        fclose(fp);
    }

    long usedMiB, totalMiB;
    if (totalKb > 0 && availKb >= 0) {
        usedMiB = (totalKb - availKb) / 1024;
        totalMiB = totalKb / 1024;
    } else {
        struct sysinfo info;
        if (sysinfo(&info) != 0) return;
        unsigned long unit = info.mem_unit ? info.mem_unit : 1;
        usedMiB = (long)((info.totalram - info.freeram - info.bufferram) * unit / (1024 * 1024));
        totalMiB = (long)(info.totalram * unit / (1024 * 1024));
    }

    char buf[64];
    snprintf(buf, sizeof(buf), "%ldMiB / %ldMiB", usedMiB, totalMiB);
    addInfo("Memory", buf);
}

/* ------------------------------------------------------------------ */
/* Output                                                              */
/* ------------------------------------------------------------------ */

static const char *ubuntuLogo[] = {
    "            .-/+oossssoo+/-            ",
    "        `:+ssssssssssssssssss+:`       ",
    "      -+ssssssssssssssssssyyssss+-     ",
    "    .ossssssssssssssssssdMMMNysssso.   ",
    "   /ssssssssssshdmmNNmmyNMMMMhssssss/  ",
    "  +sssshhhyNMMNyhhyyyyhmNMMMNhssssss+  ",
    "  ossyNMMMNyMMhsssssssssshmmmhssssssso ",
    "  ossyNMMMNyMMhsssssssssshmmmhssssssso ",
    "  +sssshhhyNMMNyhhyyyyhdNMMMNhssssss+  ",
    "   /ssssssssssshdmNNNNmyNMMMMhssssss/  ",
    "    .ossssssssssssssssdMMMNysssso.     ",
    "      -+sssssssssssssssyyyssss+-       ",
    "        `:+ssssssssssssssssss+:`       ",
    "            .-/+oossssoo+/-            ",
    NULL,
};

static const char *tuxLogo[] = {
    "            .--.            ",
    "           |o_o |           ",
    "           |:_/ |           ",
    "          //   \\ \\          ",
    "         (|     | )         ",
    "        /'\\_   _/`\\         ",
    "        \\___)=(___/         ",
    NULL,
};

static int isUbuntuLike(void) {
    return strcmp(osId, "ubuntu") == 0 || strstr(osIdLike, "ubuntu") != NULL;
}

static void printLogoWithInfo(void) {
    const char **logo = isUbuntuLike() ? ubuntuLogo : tuxLogo;
    if (!isUbuntuLike() && colorLogo[0]) colorLogo = "\033[1;37m";

    int logoLines = 0;
    while (logo[logoLines]) logoLines++;

    int maxLines = (logoLines > infoCount) ? logoLines : infoCount;

    for (int i = 0; i < maxLines; ++i) {
        if (i < logoLines)
            printf("%s%-*s%s", colorLogo, LOGO_WIDTH, logo[i], colorReset);
        else
            printf("%-*s", LOGO_WIDTH, "");

        if (i < infoCount)
            printf("  %s", infoLines[i]);

        printf("\n");
    }
}

int main(void) {
    /* Plain text when piped or when NO_COLOR is set (https://no-color.org). */
    if (!isatty(STDOUT_FILENO) || getenv("NO_COLOR")) {
        colorReset = colorLabel = colorLogo = "";
    }

    fetchOS();
    fetchHostname();
    fetchKernel();
    fetchUptime();
    fetchPackages();
    fetchShell();
    fetchResolution();
    fetchDE();
    fetchWM();
    fetchTerminal();
    fetchCPU();
    fetchGPU();
    fetchMemory();

    printLogoWithInfo();

    for (int i = 0; i < infoCount; i++) free(infoLines[i]);
    return 0;
}
