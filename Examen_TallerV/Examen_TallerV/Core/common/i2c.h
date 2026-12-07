//Este archivo es la interfaz de los dos buses I2C del montaje. Desde afuera solo se puede
//arrancar cada bus, y los demás módulos usan su handle con las funciones de la HAL.
//  - I2C1 (PB8 = SCL, PB7 = SDA, 100 kHz): RTC DS1307 (0x68) y OLED SSD1306 (0x3C), en polling.
//  - I2C2 (PB10 = SCL, PB9 = SDA, 400 kHz): MPU-6050 (0x68), leído por interrupciones.
//El RTC y el MPU tienen la misma dirección (0x68), por eso van en buses distintos.
//------------------------------------------------------------------------------------

#ifndef I2C_H //Pregunta si I2C_H todavía no se ha definido, para no incluir el archivo dos veces.
#define I2C_H //Lo define, así la próxima vez se salta todo el archivo.

#include "stm32f4xx_hal.h"  //Trae el tipo I2C_HandleTypeDef.

extern I2C_HandleTypeDef hi2c1;   //el handle del bus del RTC y del OLED, lo usan ds1307.c y oled.c
extern I2C_HandleTypeDef hi2c2;   //el handle del bus del MPU-6050, lo usa mpu.c

void i2c1_init(void);             //configura PB8/PB7 y el I2C1 a 100 kHz, y también sirve para destrabar el bus
void i2c2_init(void);             //configura PB10/PB9 y el I2C2 a 400 kHz con sus interrupciones

#endif
