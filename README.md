# Tarea 3 - Simulador de asignacion de archivos 

Video demostracion: https://youtu.be/SC91npEPN1Y
## Compilar y ejecutar (linux)
    gcc -Wall -o main main.c
    ./main          
### Ademas, se puede pasar un argumento para acelerar la simulacion:
    ./main 10       # 10x mas rapido 

El programa pide por input: tamano del disco (MB), tamano del bloque (KB),
mecanismo (`1: contigua`, `2:  enlazada` o `3: indexada`) y rango de tamano de archivos (KB, min y max).

## Funcionamiento
- El disco se divide en bloques, `owner[b]` guarda el archivo dueno de cada bloque (o libre).
- Cada 2s se crea un archivo de tamano aleatorio dentro del rango.
- Desde t=30 s, cada 5 s: se elimina un archivo aleatorio y se simula el acceso a
  una posicion logica aleatoria de otro archivo (se muestra bloque fisico y accesos).
- Termina cuando un archivo nuevo no cabe (sin espacio, o sin hueco contiguo en modo contigua)
  y muestra estadisticas finales.

### Mecanismos
- **Contigua**: first-fit, busca un hueco de N bloques seguidos. Acceso = 1.
  Fragmentacion externa = 1 - (mayor hueco / bloques libres).
- **Enlazada**: cada bloque reserva 4 bytes para el puntero al siguiente
  (util = bloque - 4 bytes). Acceso al bloque k = k+1 (recorre la cadena).
- **Indexada**: bloque indice con punteros de 4 bytes (bloque/4 punteros por indice,
  si no caben se encadenan varios). Acceso = bloques indice leidos + 1 bloque de datos.
  Los bloques indice cuentan como espacio usado.

Para enlazada e indexada la fragmentacion externa se reporta 0% (cualquier bloque libre sirve);
los huecos se muestran solo como informacion.

### Mapa del disco
`.` libre, `+` parcialmente ocupado, `#` ocupado (cada caracter agrupa varios bloques).
