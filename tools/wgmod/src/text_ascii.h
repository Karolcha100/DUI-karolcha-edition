#ifndef WG_TEXT_ASCII_H
#define WG_TEXT_ASCII_H
/* Wide string character -> printable ASCII for the panel font, shared by the panel and the LoS captions
 * (accents dropped, typographic quotes and dashes simplified, anything else '?'). */
static char wg_ascii(u32 c)
{
    static const char latin[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    if (c >= 32 && c < 127) return (char)c;
    if (c >= 0xC0 && c <= 0xFF) return latin[c - 0xC0];
    if (c == 0x2018 || c == 0x2019 || c == 0xB4) return '\'';
    if (c == 0x201C || c == 0x201D) return '"';
    if (c == 0x2013 || c == 0x2014 || c == 0x2212) return '-';
    if (c == 0xA0) return ' ';
    if (c == 0xD7) return 'x';
    if (c >= 0x100 && c < 0x180)     /* Latin Extended-A: the base letter */
        return "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiJjJjKkkLlLlLlL"
               "lLlNnNnNnnNnOoOoOoEeRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs"[c - 0x100];
    return '?';
}

/* Unit names carry the game's text markup: "#command", "#reco2" and other "#tag" words (drawn as icons in vanilla),
 * at the start or after the name. Removes every word starting with '#' in place and returns 1 when one of them was
 * #command. */
static int pm_strip_tags(char *s)
{
    int cmd = 0, word_start = 1;
    char *w = s, *p = s;
    while (*p) {
        if (*p == '#' && word_start) {
            char *e = p + 1;
            while (*e && *e != ' ') e++;
            if (e - p == 8 && p[1] == 'c' && p[2] == 'o' && p[3] == 'm' && p[4] == 'm' && p[5] == 'a' && p[6] == 'n' &&
                p[7] == 'd')
                cmd = 1;
            while (*e == ' ') e++;
            p = e;
            continue;
        }
        word_start = *p == ' ';
        *w++ = *p++;
    }
    while (w > s && w[-1] == ' ') w--;
    *w = 0;
    return cmd;
}
#endif
