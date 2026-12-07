//Este archivo es la interfaz del OLED SSD1306 de 128 x 64 (pregunta 8), que está en el I2C1
//(dirección 0x3C). Desde afuera se dibuja en un buffer en RAM (pixeles y texto) y después
//oled_update() le manda a la pantalla lo que cambió.

//La pantalla se usa en su orientación nativa, en horizontal, vista con su fila de pines
//(VCC, GND, SCL, SDA) arriba: 128 de ancho por 64 de alto, x hacia la derecha e y hacia abajo.
//El texto va en filas de 8 pixeles: fila 0 = y de 0 a 7, fila 1 = y de 8 a 15... (8 filas).
//------------------------------------------------------------------------------------

#ifndef OLED_H //Pregunta si OLED_H todavía no se ha definido, para no incluir el archivo dos veces.
#define OLED_H //Lo define, así la próxima vez se salta todo el archivo.

#include <stdint.h>   //Permite usar uint32_t.

#define OLED_ANCHO  128U    //ancho de la pantalla (columnas del SSD1306)
#define OLED_ALTO   64U     //alto de la pantalla (filas del SSD1306)

void oled_init(void);                                          //manda la secuencia de arranque y deja la pantalla en negro
void oled_clear(void);                                         //borra el buffer
void oled_pixel(uint32_t x, uint32_t y);                       //prende un pixel del buffer
void oled_text(uint32_t x, uint32_t fila, const char *texto);  //escribe texto (5x7, 6 px por letra, 21 letras por fila)
void oled_update(void);                                        //manda al OLED solo lo que cambió del buffer

#endif
