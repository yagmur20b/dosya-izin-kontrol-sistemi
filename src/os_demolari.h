#ifndef OS_DEMOLARI_H
#define OS_DEMOLARI_H

/* Sanal diskten bagimsiz isletim sistemi gosterimleri. Basariliysa 0 doner. */
int sinyal_demo(void);       /* kill, SIGUSR1, SIGTERM, SIGKILL */
int zamanlama_demo(void);    /* FCFS ve Round Robin */
int kilitlenme_demo(void);   /* deadlock ve cozumu */

#endif
