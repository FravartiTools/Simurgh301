#pragma once
/* Carica i pacchetti compilati per l'ER-301 hardware (am335x) dentro la versione per MPC.
 * Sono oggetti ELF rilocabili ARM hard-float: stesso processore di famiglia, stessa convenzione di chiamata. */
#ifdef __cplusplus
extern "C" {
#endif
int hwmod_is(const char *path);                       /* 1 se e' un pacchetto hardware */
void *hwmod_open(const char *path);                   /* 0 = errore, vedi hwmod_error() */
int hwmod_owns(void *handle);
void *hwmod_sym(void *handle, const char *name);
void hwmod_close(void *handle);
const char *hwmod_error(void);
#ifdef __cplusplus
}
#endif
