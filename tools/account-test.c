/* The sign-in and the lists of an account against account-server.py. usage: account-test FOLDER CA */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "account.h"
#include "net.h"
#include "youtube.h"
static int failed;
static const char *folder;
static struct ui_account a;
static void check(int ok, const char *what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); failed += !ok; }
static void plan(const char *text) { char p[300]; snprintf(p, sizeof p, "%s/plan", folder); FILE *f = fopen(p, "w"); fputs(text, f); fclose(f); }
static int wait_for(enum ui_account_state s, int tenths) { for (; tenths > 0; tenths--) { account_look(&a); if (a.state == s) return 1; usleep(100000); } return 0; }
static int kept(void) { char p[300]; struct stat s; snprintf(p, sizeof p, "%s/account.txt", folder); return stat(p, &s) ? 0 : (int)(s.st_mode & 0777); }
static int list(enum ui_list from, struct ui_result *r) { int n; yt_search("", from); for (int i = 0; i < 100 && (n = yt_found(r, 48)) == UI_SEARCHING; i++) usleep(50000); return n; }

int main(int argc, char **argv)
{
    static struct ui_result r[48];
    if (argc < 3) return 2;
    folder = argv[1]; net_certificates(argv[2]);
    account_init(folder); yt_start();
    if (argc > 3) {                                             /* the second start: is the key still there? */
        account_look(&a);
        check(a.state == ACCOUNT_IN && !strcmp(a.name, "Тест \"Ім'я\""), "signed in after a restart");
        check(list(UI_SUBSCRIPTIONS, r) == 48, "subscriptions with a new ticket");
        account_do(SIGN_OUT);
        check(wait_for(ACCOUNT_OUT, 50) && !kept(), "signed out, the key is deleted");
        usleep(500000); account_look(&a);
        check(!a.note, "Google was told");
        check(list(UI_FOR_YOU, r) == UI_NO_ANSWER, "no list without an account");
        printf("%s\n", failed ? "FAILED" : "ALL OK");
        return failed;
    }
    account_look(&a); check(a.state == ACCOUNT_OUT, "nobody at first");
    check(list(UI_FOR_YOU, r) == UI_NO_ANSWER, "no list without an account");
    plan("page"); account_do(SIGN_IN); account_look(&a); check(a.state == ACCOUNT_ASKING, "asking at once");
    check(wait_for(ACCOUNT_OUT, 50) && a.note, "a page that is not understood");
    plan("elsewhere"); account_do(SIGN_IN); check(wait_for(ACCOUNT_OUT, 50) && a.note, "a script of another host is not asked for");
    plan("short wait"); account_do(SIGN_IN); check(wait_for(ACCOUNT_CODE, 50) && !strcmp(a.code, "ABC-DEF-GHJK") && a.seconds > 0, "a code");
    check(wait_for(ACCOUNT_OUT, 90) && a.note, "the code runs out"); 
    plan("deny"); account_do(SIGN_IN); check(wait_for(ACCOUNT_CODE, 50) && wait_for(ACCOUNT_OUT, 60) && a.note, "refused on the phone"); 
    plan("wait"); account_do(SIGN_IN); check(wait_for(ACCOUNT_CODE, 50), "a code"); account_do(SIGN_STOP);
    check(wait_for(ACCOUNT_OUT, 10) && !a.note, "cancelled at once");
    account_do(SIGN_IN); account_do(SIGN_STOP); check(wait_for(ACCOUNT_OUT, 20), "cancelled before it began");
    check(!kept(), "nothing is kept without a sign-in");
    usleep(500000); plan("x"); account_do(SIGN_IN);
    check(wait_for(ACCOUNT_IN, 120) && !strcmp(a.name, "Тест \"Ім'я\""), "signed in"); check(kept() == 0600, "the key's file is private");
    int n = list(UI_FOR_YOU, r);
    check(n == 2 && !strcmp(r[0].title, "Відео \"1\"") && !strcmp(r[0].channel, "Канал") && !strcmp(r[0].about, "5 тис. переглядів · вчора") && r[0].seconds == 754, "for you: the new form");
    check(n == 2 && !strcmp(r[1].title, "Плитка 4") && !strcmp(r[1].channel, "Канал") && !strcmp(r[1].about, "7 переглядів · 2 дні тому") && r[1].seconds == 3723, "for you: the old form");
    check(!strcmp(r[0].owner, "UC0000000000000000000001") && !*r[1].owner, "whose the videos are");
    check(list(UI_WATCHED, r) == 2 && !strcmp(r[0].title, "Плитка 9"), "the history of the account");
    plan("over"); check(list(UI_SUBSCRIPTIONS, r) == 48, "a ticket that is over before its time");
    static char next[UI_NEXT];
    check(yt_next(next, sizeof next) == 7, "there is a next page"); yt_more(next, UI_SUBSCRIPTIONS);
    for (n = UI_SEARCHING; n == UI_SEARCHING; usleep(50000)) n = yt_found(r, 48);
    check(n == 5 && !strcmp(r[0].title, "Плитка 60") && !yt_next(next, sizeof next), "the next page is the last");
    plan("redirect"); check(list(UI_SUBSCRIPTIONS, r) == UI_NO_ANSWER, "never sent to another address");
    account_look(&a); check(a.state == ACCOUNT_IN, "still signed in");
    plan("x");
    printf("%s\n", failed ? "FAILED" : "ALL OK");
    return failed;
}
