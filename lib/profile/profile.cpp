#include <Arduino.h>
#include <Preferences.h>
#include "profile.h"

static Preferences prefs;

char lang = 'E';       // 'E'=ESP, 'I'=ENG
int age = 0;
char gender = ' ';     // 'M'=masculino, 'F'=femenino
int conditionSel = 0;   // 0=Ninguna, 1=Asma controlada, 2=Hipertension
bool conditions = false; // derivado de conditionSel
char ageInput[4] = {0};
int ageIdx = 0;

// Hoja1: Edad x Genero (en reposo) [fila][0]=Mujer, [1]=Hombre
const Range tableAge[9][2] = {
    {{100,160},{100,160}},  // 0-1
    {{90,150},{90,150}},    // 1-3
    {{80,140},{80,140}},    // 4-5
    {{70,120},{70,120}},    // 6-12
    {{60,100},{60,100}},    // 13-17
    {{60,95},{55,90}},      // 18-25
    {{60,95},{55,90}},      // 26-35
    {{60,100},{60,95}},     // 36-45
    {{60,100},{60,95}}      // 46-55
};

// Padecimientos [idx-1][0]=Mujer, [1]=Hombre.
// Orden: 1=Asma controlada, 2=Hipertension.
const Range tableDisease[2][2] = {
    {{65,100},{60,95}},   // 1: Asma controlada
    {{60,95},{60,90}}     // 2: Hipertension
};

int ageToRow(int a) {
    if (a <= 1)  return 0;
    if (a <= 3)  return 1;
    if (a <= 5)  return 2;
    if (a <= 12) return 3;
    if (a <= 17) return 4;
    if (a <= 25) return 5;
    if (a <= 35) return 6;
    if (a <= 45) return 7;
    return 8;
}

void computeRange(int &lo, int &hi)
{
    int g = (gender == 'M') ? 1 : 0;

    if (conditionSel > 0 && conditionSel <= 2)
    {
        Range r = tableDisease[conditionSel - 1][g];
        lo = r.lo; hi = r.hi;
    }
    else
    {
        int row = ageToRow(age);
        lo = tableAge[row][g].lo;
        hi = tableAge[row][g].hi;
    }
}

void saveProfile()
{
    prefs.begin("profile", false);
    prefs.putBool("configured", true);
    prefs.putChar("lang", lang);
    prefs.putUInt("age", age);
    prefs.putChar("gender", gender);
    prefs.putUInt("conditionSel", conditionSel);
    prefs.end();
}

bool loadProfile()
{
    prefs.begin("profile", true);
    bool configured = prefs.getBool("configured", false);
    if (configured)
    {
        lang = prefs.getChar("lang", 'E');
        age = prefs.getUInt("age", 0);
        gender = prefs.getChar("gender", ' ');
        conditionSel = prefs.getUInt("conditionSel", 0);
        if (conditionSel > 2) conditionSel = 0;
        conditions = (conditionSel > 0);
    }
    prefs.end();
    return configured;
}

void resetProfile()
{
    prefs.begin("profile", false);
    prefs.clear();
    prefs.end();
}

bool profileIsValid()
{
    return age > 0 && (gender == 'M' || gender == 'F');
}

int profileToJson(char *buf, size_t n)
{
    // Se conservan exercise/sport/level en 0 por compatibilidad con la app;
    // el dispositivo ya no usa actividad/deporte.
    return snprintf(buf, n,
        "{\"lang\":\"%c\",\"age\":%d,\"gender\":\"%c\",\"exercise\":0,"
        "\"sport\":0,\"level\":0,\"condition\":%d}",
        lang, age, (gender ? gender : ' '), conditionSel);
}

// Extrae un entero por clave: busca "\"clave\":". Sin parser JSON
// completo: el protocolo es nuestro y las claves son fijas.
static bool jsonInt(const char *json, const char *key, int *out)
{
    char pat[24];
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    *out = atoi(p + strlen(pat));
    return true;
}

static bool jsonChar(const char *json, const char *key, char *out)
{
    char pat[24];
    snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    char c = p[strlen(pat)];
    if (c) { *out = c; return true; }
    return false;
}

bool profileFromJson(const char *json)
{
    if (!json || !strchr(json, '{')) return false;
    int v;
    char c;

    if (jsonChar(json, "lang", &c) && (c == 'E' || c == 'I')) lang = c;
    if (jsonInt(json, "age", &v)) age = constrain(v, 0, 120);
    if (jsonChar(json, "gender", &c) && (c == 'M' || c == 'F')) gender = c;
    // exercise/sport/level se ignoran: el dispositivo ya no los usa.
    // Valores viejos 3-6 se descartan (ya no existen esos padecimientos).
    if (jsonInt(json, "condition", &v)) conditionSel = (v >= 0 && v <= 2) ? v : 0;
    conditions = (conditionSel > 0);
    return true;
}
