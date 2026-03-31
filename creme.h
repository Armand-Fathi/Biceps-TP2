#ifndef CREME_H
#define CREME_H

int run_servbeuip(const char *pseudo);

int creme_send_liste(void);
int creme_send_msg(const char *pseudo, const char *message);
int creme_send_all(const char *message);

#endif /* CREME_H */