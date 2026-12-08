/* json.c: JSON with cJSON and patterns with tiny-regex-c, both built in
 * (#include <cJSON.h>, <re.h>): a document taken apart, changed and printed;
 * then the numbers found in a line of text. */
#include <cJSON.h>
#include <re.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    const char *doc = "{\"board\":\"FRANK M2\",\"cpu\":{\"mhz\":504,\"cores\":2},\"drives\":[\"C:\",\"D:\"]}";
    cJSON *j = cJSON_Parse(doc);
    if (!j) return printf("not JSON\n"), 1;
    const cJSON *cpu = cJSON_GetObjectItem(j, "cpu");
    printf("%s: %d MHz, %d cores, %d drives\n", cJSON_GetObjectItem(j, "board")->valuestring,
           cJSON_GetObjectItem(cpu, "mhz")->valueint, cJSON_GetObjectItem(cpu, "cores")->valueint,
           cJSON_GetArraySize(cJSON_GetObjectItem(j, "drives")));
    cJSON_AddStringToObject(j, "firmware", "frank-dev");
    char *out = cJSON_Print(j);
    printf("%s\n", out);
    cJSON_free(out);
    cJSON_Delete(j);

    const char *text = "PicoMite 8.00 RC2, 504 MHz, 8 MB of PSRAM";
    re_t number = re_compile("[0-9][0-9.]*");
    printf("numbers in \"%s\":", text);
    for (const char *p = text;;) {
        int len, at = re_matchp(number, p, &len);
        if (at < 0 || !len) break;
        printf(" %.*s", len, p + at);
        p += at + len;
    }
    printf("\n");
    return 0;
}
