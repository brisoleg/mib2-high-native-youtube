/*
 * The user's YouTube account, joined the way a television does it: a code on the screen, confirmed on the phone.
 * The program never sees a password. What it gets is a key that Google lists as "YouTube TV" and can take back.
 * The key is kept in account.txt, readable for the owner only, and is never written to a log.
 */
#ifndef MIBTUBE_ACCOUNT_H
#define MIBTUBE_ACCOUNT_H
#include "ui.h"
void account_init(const char *folder);          /* NULL: forgotten when the program ends */
void account_do(enum ui_sign what);             /* returns at once */
void account_look(struct ui_account *to);
/* A request in the name of the account: the television's version of WHAT, with more fields (",\"a\":1"). free() the
 * answer. NULL: nobody is signed in, or no answer */
char *account_ask(void **session, const char *what, const char *fields, const volatile int *stop);
#endif
