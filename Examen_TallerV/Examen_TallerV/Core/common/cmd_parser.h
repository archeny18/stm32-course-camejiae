//Este archivo es la "cara" del parser, dice qué comandos existen y cómo queda guardado un
//comando después de separar la línea en palabras. No tiene nada de hardware.
//------------------------------------------------------------------------------------

#ifndef CMD_PARSER_H //Pregunta si CMD_PARSER_H todavía no se ha definido, para no incluir el archivo dos veces.
#define CMD_PARSER_H //Lo define, así la próxima vez se salta todo el archivo.

#include <stdbool.h>  //Permite usar el tipo bool (true/false).
#include <stdint.h>   //Permite usar uint8_t y los demás enteros de tamaño fijo.

#define CMD_MAX_ARGS  4U  //máximo de argumentos que puede llevar un comando después de su nombre

//La lista de comandos que el parser conoce, cada uno con su número que funciona como su identidad
typedef enum {
    CMD_HELP,
    CMD_MCO,        //fuente del MCO1
    CMD_MCOPRE,     //prescaler del MCO1
    CMD_SETTIME,    //poner la hora del RTC
    CMD_TIME,       //leer la hora del RTC
    CMD_SETDATE,    //poner la fecha del RTC
    CMD_DATE,       //leer la fecha del RTC
    CMD_CAPTURA,    //iniciar una captura del MPU-6050
    CMD_DATOS,      //imprimir la captura
    CMD_ACEL,       //leer la aceleración actual del MPU-6050
    CMD_COLOR,      //color del LED RGB
    CMD_VEL,        //velocidad de la respiración del LED RGB
    CMD_PANTALLA,   //qué pantalla muestra el OLED
    CMD_UNKNOWN     //se usa cuando la palabra no está en la tabla, siempre va de último
} cmd_id_t;

//Así queda guardado un comando ya separado en partes
typedef struct {
    cmd_id_t    id;                   //qué comando es, o CMD_UNKNOWN si no está en la tabla
    const char *name;                 //la primera palabra, tal como se escribió
    uint8_t     argc;                 //cuántos argumentos vienen después del nombre
    const char *argv[CMD_MAX_ARGS];   //los argumentos, cada uno termina en '\0'
    bool        too_many_args;        //queda en true si se escribieron más argumentos de los permitidos
} cmd_t;

//Separa la línea sin copiarla, cambiando los espacios por '\0'. Devuelve false si la línea está vacía.
bool cmd_parse(char *line, cmd_t *cmd);

#endif
