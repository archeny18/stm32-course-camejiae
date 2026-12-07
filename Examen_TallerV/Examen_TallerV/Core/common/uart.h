//Este archivo es la interfaz de la UART (pregunta 3): la USART2 (PA2 = TX, PA3 = RX,
//conectada al ST-LINK) a 115200 baudios. Es la etapa 4 de la Tarea 3, con recepción por DMA
//en dos bloques ping-pong (que terminan con IDLE) y transmisión por DMA. Cada línea recibida
//se pasa al parser y a commands_execute().
//------------------------------------------------------------------------------------

#ifndef UART_H //Pregunta si UART_H todavía no se ha definido, para no incluir el archivo dos veces.
#define UART_H //Lo define, así la próxima vez se salta todo el archivo.

void uart_init(void);                //configura la USART2 y sus DMA, y arranca la recepción
void uart_loop(void);                //procesa los bloques recibidos y manda el texto pendiente
void uart_print(const char *texto);  //agrega texto para enviar, de cualquier largo (si no cabe, espera a que el DMA libere espacio)

#endif
