//Este archivo es la interfaz del módulo de comandos. Recibe un comando que ya pasó por el
//parser, revisa los argumentos, hace la acción e imprime la respuesta con uart_print().
//------------------------------------------------------------------------------------

#ifndef COMMANDS_H //Pregunta si COMMANDS_H todavía no se ha definido, para no incluir el archivo dos veces.
#define COMMANDS_H //Lo define, así la próxima vez se salta todo el archivo.

#include "cmd_parser.h"   //Trae el tipo cmd_t, que es lo que recibe la función.

//Ejecuta 'cmd' e imprime la respuesta por la UART.
void commands_execute(const cmd_t *cmd);

#endif

/*Hiiii*/
