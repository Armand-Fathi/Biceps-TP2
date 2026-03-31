#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <readline/readline.h>
#include <readline/history.h>
#include <string.h>
#include <sys/wait.h>
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include "creme.h"

#define NBMAXC 10

#ifdef TRACE
#define TRACE_PRINTF(...) printf(__VA_ARGS__)
#define TRACE_FPRINTF(...) fprintf(__VA_ARGS__)
#else
#define TRACE_PRINTF(...) do { } while (0)
#define TRACE_FPRINTF(...) do { } while (0)
#endif

#define BICEPS_VERSION "2.0"

static char **Mots = NULL;
static int NMots = 0;
pid_t beuip_server_pid = -1; // Sauvegarde du PID du serveur BEUIP

typedef int(func)(int,char**);

typedef struct {
    char* name;
    func* fptr;
} intern_command;

intern_command intern_command_matrix[NBMAXC];
unsigned int intern_command_number=0;

char *copyString(char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *p = malloc(n + 1);
    if (!p) return NULL;
    memcpy(p, s, n + 1);
    return p;
}

static void freeMots(void) {
    if (!Mots) return;
    for (int i = 0; i < NMots; i++) free(Mots[i]);
    free(Mots);
    Mots = NULL;
    NMots = 0;
}

char* createprompt(void) {
    char hostname[100];
    if (gethostname(hostname, sizeof(hostname)) == -1) return NULL;
    char *user = getenv("USER");
    if (!user) user = "Unknown";
    char symbol = (geteuid() == 0) ? '#' : '$';
    size_t len = strlen(user) + strlen(hostname) + 4;
    char *prompt = malloc(len);
    if (!prompt) return NULL;
    snprintf(prompt, len, "%s@%s%c ", user, hostname, symbol);
    return prompt;
}

static char *skipSpaces(char *s) {
    while (s && (*s == ' ' || *s == '\t' || *s == '\n')) s++;
    return s;
}

static void rstripSpaces(char *s) {
    if (!s) return;
    size_t n = strlen(s);
    while (n > 0 && (s[n-1] == ' ' || s[n-1] == '\t' || s[n-1] == '\n')) {
        s[n-1] = '\0';
        n--;
    }
}

int analyseCom(char *b) {
    if (!b) return 0;
    freeMots();
    char *tmp1 = copyString(b);
    if (!tmp1) return -1;
    int count = 0;
    char *p1 = tmp1;
    char *tok;
    while ((tok = strsep(&p1, " \t\n")) != NULL) {
        if (*tok == '\0') continue;
        count++;
    }
    free(tmp1);
    NMots = count;
    Mots = malloc((NMots + 1) * sizeof(*Mots));
    if (!Mots) { NMots = 0; return -1; }
    char *tmp2 = copyString(b);
    if (!tmp2) { freeMots(); return -1; }
    char *p2 = tmp2;
    int i = 0;
    while ((tok = strsep(&p2, " \t\n")) != NULL) {
        if (*tok == '\0') continue;
        Mots[i] = copyString(tok);
        i++;
    }
    Mots[i] = NULL;
    free(tmp2);
    return NMots;
}

void ajouteCom(char* command_name, func* command_fptr){
    if(intern_command_number==NBMAXC){
        TRACE_FPRINTF(stderr,"the intern_command_matrix is full now\n");
        exit(EXIT_FAILURE);
    } else {
        intern_command_matrix[intern_command_number].name=command_name;
        intern_command_matrix[intern_command_number].fptr=command_fptr;
        ++intern_command_number;
    }
}

/* Commandes internes */
int Sortie(int N, char *P[]) { 
    (void)N; (void)P;  
    // Tuer proprement le serveur s'il tourne avant de quitter
    if (beuip_server_pid > 0) {
        kill(beuip_server_pid, SIGTERM);
        waitpid(beuip_server_pid, NULL, 0);
    }
    exit(0); 
}

int Cd(int N, char *P[]) {
    (void)N;
    const char *dest = P[1] ? P[1] : (getenv("HOME") ? getenv("HOME") : "/");
    if (chdir(dest) != 0) perror("cd");
    return 0;
}

int Pwd(int N, char *P[]) {
    (void)N; (void)P;
    char buf[PATH_MAX];
    if (getcwd(buf, sizeof(buf))) printf("%s\n", buf);
    else perror("pwd");
    return 0;
}

int Vers(int N, char *P[]) {
    (void)N; (void)P;
    printf("biceps version %s\n", BICEPS_VERSION);
    return 0;
}

int Beuip(int N, char *P[]) {
    if (N < 2) {
        printf("usage: beuip start <pseudo> | beuip stop\n");
        return 1;
    }
    if (strcmp(P[1], "start") == 0 && N == 3) {
        if (beuip_server_pid > 0) {
            printf("Le serveur BEUIP est deja lance (PID: %d)\n", beuip_server_pid);
            return 1;
        }
        pid_t pid = fork();
        if (pid == 0) { // Fils : lance le serveur
            run_servbeuip(P[2]);
            exit(0);
        } else if (pid > 0) {
            beuip_server_pid = pid;
            printf("Serveur BEUIP lance en arriere-plan (PID: %d)\n", pid);
        } else {
            perror("fork");
        }
    } else if (strcmp(P[1], "stop") == 0) {
        if (beuip_server_pid > 0) {
            kill(beuip_server_pid, SIGTERM);
            waitpid(beuip_server_pid, NULL, 0); // Attend la fin du broadcast code 0
            printf("Serveur BEUIP arrete proprement.\n");
            beuip_server_pid = -1;
        } else {
            printf("Aucun serveur BEUIP n'est en cours d'execution.\n");
        }
    } else {
        printf("Commande beuip invalide.\n");
    }
    return 0;
}

/* --- Etape 3.4 --- */
static void build_string(char *dst, size_t max, int start, int N, char *P[]) {
    dst[0] = '\0';
    for (int i = start; i < N; i++) {
        if (i > start) strncat(dst, " ", max - strlen(dst) - 1);
        strncat(dst, P[i], max - strlen(dst) - 1);
    }
}

int Mess(int N, char *P[]) {
    if (N < 2) {
        printf("usage: mess liste | mess to <pseudo> <msg> | mess all <msg>\n");
        return 1;
    }
    if (strcmp(P[1], "liste") == 0) {
        creme_send_liste();
    } else if (strcmp(P[1], "to") == 0 && N >= 4) {
        char msg[512];
        build_string(msg, sizeof(msg), 3, N, P);
        creme_send_msg(P[2], msg);
    } else if (strcmp(P[1], "all") == 0 && N >= 3) {
        char msg[512];
        build_string(msg, sizeof(msg), 2, N, P);
        creme_send_all(msg);
    } else {
        printf("Syntaxe invalide pour mess.\n");
    }
    return 0;
}

void majComInt(void) {
    ajouteCom("exit",Sortie);
    ajouteCom("cd",Cd);
    ajouteCom("pwd",Pwd);
    ajouteCom("vers",Vers);
    ajouteCom("beuip", Beuip);
    ajouteCom("mess", Mess);
}

int execComInt(int NMots, char **Mots){
    for(unsigned int i=0;i<intern_command_number;++i){
        if(strcmp(intern_command_matrix[i].name,Mots[0])==0){
            intern_command_matrix[i].fptr(NMots, Mots);
            return 1;
        }
    }
    return 0;
}

int execComExt(char **Mots){
    if (!Mots || !Mots[0]) return 0;
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        execvp(Mots[0], Mots);
        perror(Mots[0]);
        _exit(127);
    } else {
        int status;
        pid_t w;
        do { w = waitpid(pid, &status, 0); } while (w == -1 && errno == EINTR);
        if (w == -1) return -1;
        if (WIFEXITED(status)) return WEXITSTATUS(status);
        if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    }
    return 0;
}

int execLine(char *line) {
    if (!line) return 0;
    char *work = copyString(line);
    if (!work) return -1;
    char *p = work;
    char *seg;
    while ((seg = strsep(&p, ";")) != NULL) {
        seg = skipSpaces(seg);
        rstripSpaces(seg);
        if (!seg || *seg == '\0') continue;
        int n = analyseCom(seg);
        if (n <= 0) continue;
        if(execComInt(NMots, Mots) == 0) execComExt(Mots);
    }
    free(work);
    return 0;
}

int main(void) {
    char *prompt = createprompt();
    if (!prompt) return EXIT_FAILURE;
    majComInt();
    while (1) {
        char *line = readline(prompt);
        if (!line) break; // Ctrl-D
        if (*line) add_history(line);
        execLine(line);
        free(line);
    }
    Sortie(0, NULL); // S'assurer que le serveur est bien tué si on quitte par Ctrl-D
    freeMots();
    free(prompt);
    return EXIT_SUCCESS;
}