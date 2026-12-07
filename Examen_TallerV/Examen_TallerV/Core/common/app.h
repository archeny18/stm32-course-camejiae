/* Core/common/app.h — las dos funciones de la aplicación (Core/app_examen/app.c) */
//Este archivo funciona como una especie de interfaz de la aplicación. Tiene dos operaciones
//principales: una para inicializar y otra para ejecutar la aplicación.
//------------------------------------------------------------------------------------

#ifndef APP_H //Pregunta si APP_H todavía no ha sido definido para evitar que el archivo se incluya varias veces  en la compilación y de errores.
#define APP_H //Indica que APP_H ya se definió y evita que se incluya inncesariamente

#include <stdbool.h>
#include <stdint.h>

extern uint32_t pantalla;   //pantalla del OLED: 0 hora, 1 LED RGB, 2 pelotita. La cambia el comando "pantalla"
extern bool mpu_vivo;       //true si están llegando muestras del MPU (app_loop lo revisa cada 200 ms). Lo usan captura, datos y acel

void app_init(void);   //Esta función se encarga de preparar la aplicación antes de comenzar a ejecutarla.
//Se llama una sola vez desde main.c, después de configurar la señal de reloj y el heartbeat.
//Aquí se inicializan la UART, los dos I2C, el OLED, el MPU-6050 y el LED RGB

void app_loop(void);   //es como el mandadero constante, hace las tareas repetitivas, como leer entradas, consultar sensores, procesar información... Se ejecuta desde main.c

#endif

//No soy la autora de este código XD, pero marco la tarea: Catalina Mejía Estepa 
