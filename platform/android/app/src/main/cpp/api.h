/* The game without a screen: the app asks for JSON and sends commands. */
#pragma once
void        api_init(void);
int         api_tick(void);              /* call often; 1 = something changed */
int         api_rest(void);              /* ms until the next call is worth making */
const char *api_get(const char *what);   /* "market 0 1 0", "asset 5", ... -> JSON */
const char *api_do(const char *cmd);     /* "order ...", "save 2", ... -> {"ok":1,"msg":"..."} */
void        api_leave(void);             /* the app goes to the background: save */
