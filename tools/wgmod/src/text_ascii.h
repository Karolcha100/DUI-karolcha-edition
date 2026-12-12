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
#endif
