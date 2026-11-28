#pragma once
#include <stddef.h>

struct Range { int lo; int hi; };

// Perfil de usuario (persistido en NVS)
extern char lang;          // 'E'=ESP, 'I'=ENG
extern int age;
extern char gender;        // 'M'=masculino, 'F'=femenino
extern int conditionSel;   // 0=Ninguna, 1=Asma controlada, 2=Hipertension
extern bool conditions;    // derivado de conditionSel
extern char ageInput[4];
extern int ageIdx;

// Tabla de rango BPM en reposo por edad y padecimiento.
// Ya no hay tablas de deporte/actividad: el registro solo pide edad,
// sexo y padecimiento.
extern const Range tableAge[9][2];
extern const Range tableDisease[2][2];

int ageToRow(int a);
void computeRange(int &lo, int &hi);
void saveProfile();
bool loadProfile();
void resetProfile();

// Registro completo (edad y genero definidos). Si es false al arrancar,
// el firmware entra al onboarding.
bool profileIsValid();

// JSON del perfil para BLE (app movil). Serializacion a medida, sin
// dependencias: mismas claves que profileFromJson.
//   {"lang":"E","age":30,"gender":"M","exercise":1,"sport":0,"level":0,"condition":0}
int  profileToJson(char *buf, size_t n);
bool profileFromJson(const char *json);   // aplica claves presentes
