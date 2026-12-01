
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define PTR_SIZE 4           
#define LIBRE   -1

typedef enum { CONTIGUA = 1, ENLAZADA, INDEXADA } Modo;

typedef struct {
    int id;
    long size;               // bytes de datos del archivo 
    int n_datos;             //bloques de datos, 
    int n_indice;            // bloques indice 
    int n_total;             // n_datos + n_indice 
    int *bloques;            // ubicacion fisica:
    int activo;
} Archivo;

static int  *owner;          
static int   n_bloques;
static long  bloque_bytes;
static Modo  modo;
static Archivo *archivos;   
static int   n_creados = 0, n_eliminados = 0, n_activos = 0;
static long  total_accesos = 0, n_accesos = 0;
static int   bloques_usados = 0;

static const char *nombre_modo(void) {
    return modo == CONTIGUA ? "1" : modo == ENLAZADA ? "2" : "3";
}

static long ceil_div(long a, long b) { return (a + b - 1) / b; }
static void fragmentacion(int *libres, int *huecos, int *mayor, double *pct) {
    int l = 0, h = 0, m = 0, run = 0;
    for (int i = 0; i < n_bloques; i++) {
        if (owner[i] == LIBRE) {
            l++; run++;
            if (run == 1) h++;
            if (run > m) m = run;
        } else run = 0;
    }
    *libres = l; *huecos = h; *mayor = m;
    *pct = (modo == CONTIGUA && l) ? (1.0 - (double)m / l) * 100.0 : 0.0;
}

static void mostrar_mapa(void) {
    int cols = n_bloques < 64 ? n_bloques : 64;
    printf("   Mapa: [");
    for (int c = 0; c < cols; c++) {
        int ini = (long)c * n_bloques / cols, fin = (long)(c + 1) * n_bloques / cols;
        int ocup = 0;
        for (int b = ini; b < fin; b++) if (owner[b] != LIBRE) ocup++;
        putchar(ocup == 0 ? '.' : (ocup == fin - ini ? '#' : '+'));
    }
    printf("]  (. libre, + parcial, # ocupado)\n");
}
static int asignar(Archivo *f) {
    int need = f->n_total, libres = 0;
    for (int i = 0; i < n_bloques; i++) if (owner[i] == LIBRE) libres++;
    if (libres < need) return 1;

    f->bloques = malloc(sizeof(int) * need);
    if (modo == CONTIGUA) {
        int run = 0, inicio = -1;
        for (int i = 0; i < n_bloques; i++) {
            if (owner[i] == LIBRE) { if (++run == need) { inicio = i - need + 1; break; } }
            else run = 0;
        }
        if (inicio < 0) { free(f->bloques); f->bloques = NULL; return 2; }
        for (int k = 0; k < need; k++) f->bloques[k] = inicio + k;
    } else { 
        int k = 0;
        for (int i = 0; i < n_bloques && k < need; i++)
            if (owner[i] == LIBRE) f->bloques[k++] = i;
    }
    for (int k = 0; k < need; k++) owner[f->bloques[k]] = f->id;
    bloques_usados += need;
    return 0;
}

static void liberar(Archivo *f) {
    for (int k = 0; k < f->n_total; k++) owner[f->bloques[k]] = LIBRE;
    bloques_usados -= f->n_total;
    free(f->bloques); f->bloques = NULL;
    f->activo = 0;
}

static void imprimir_bloques(const Archivo *f) {
    printf("  Bloques fisicos: ");
    if (modo == CONTIGUA) {
        printf("%d..%d (%d bloques)\n", f->bloques[0], f->bloques[f->n_total - 1], f->n_total);
        return;
    }
    if (modo == INDEXADA) printf("indice=");
    for (int k = 0; k < f->n_total; k++) {
        if (k > 0) printf(k == f->n_indice && modo == INDEXADA ? " | datos=" : ",");
        else if (modo == ENLAZADA) { }
        if (k >= 24) { printf("... (%d en total)", f->n_total); break; }
        printf("%d", f->bloques[k]);
    }
    printf("\n");
}

static int crear_archivo(long min_kb, long max_kb, int t) {
    Archivo *f = &archivos[n_creados];
    memset(f, 0, sizeof(*f));
    f->id = n_creados;
    long kb_bytes = 1024;
    long lo = min_kb * kb_bytes, hi = max_kb * kb_bytes;
    f->size = lo + (hi > lo ? rand() % (hi - lo + 1) : 0);

    if (modo == ENLAZADA) {
        long util = bloque_bytes - PTR_SIZE;
        f->n_datos = (int)ceil_div(f->size, util);
        f->n_indice = 0;
    } else if (modo == INDEXADA) {
        long ptrs = bloque_bytes / PTR_SIZE;
        f->n_datos = (int)ceil_div(f->size, bloque_bytes);
        f->n_indice = (int)ceil_div(f->n_datos, ptrs);
    } else {
        f->n_datos = (int)ceil_div(f->size, bloque_bytes);
    }
    f->n_total = f->n_datos + f->n_indice;

    int r = asignar(f);
    if (r != 0) {
        printf("[t=%3ds] No se pudo crear archivo %d (%ld bytes, %d bloques): %s\n",
               t, f->id, f->size, f->n_total,
               r == 1 ? "NO HAY ESPACIO SUFICIENTE" : "FRAGMENTACION EXTERNA");
        return r;
    }
    f->activo = 1;
    n_creados++; n_activos++;
    printf("[t=%3ds] CREAR archivo %d: %ld bytes -> %d bloques (%d datos + %d indice)\n",
           t, f->id, f->size, f->n_total, f->n_datos, f->n_indice);
    imprimir_bloques(f);
    mostrar_mapa();
    return 0;
}
static Archivo *archivo_aleatorio(void) {
    if (n_activos == 0) return NULL;
    int k = rand() % n_activos;
    for (int i = 0; i < n_creados; i++)
        if (archivos[i].activo && k-- == 0) return &archivos[i];
    return NULL;
}

static void eliminar_aleatorio(int t) {
    Archivo *f = archivo_aleatorio();
    if (!f) return;
    printf("[t=%3ds] ELIMINAR archivo %d (libera %d bloques)\n", t, f->id, f->n_total);
    liberar(f);
    n_activos--; n_eliminados++;
    mostrar_mapa();
}

static void acceder_aleatorio(int t) {
    Archivo *f = archivo_aleatorio();
    if (!f) return;
    long pos = rand() % f->size;
    int accesos, fisico;

    if (modo == CONTIGUA) {
        int k = (int)(pos / bloque_bytes);
        fisico = f->bloques[k];
        accesos = 1;
    } else if (modo == ENLAZADA) {
        long util = bloque_bytes - PTR_SIZE;
        int k = (int)(pos / util);
        fisico = f->bloques[k];
        accesos = k + 1;
    } else {
        int k = (int)(pos / bloque_bytes);
        long ptrs = bloque_bytes / PTR_SIZE;
        fisico = f->bloques[f->n_indice + k];
        accesos = (int)(k / ptrs) + 1 + 1;
    }
    total_accesos += accesos; n_accesos++;
    printf("[t=%3ds] ACCESO archivo %d, posicion logica %ld -> bloque fisico %d, accesos necesarios: %d\n",
           t, f->id, pos, fisico, accesos);
    int l, h, m; double p;
    fragmentacion(&l, &h, &m, &p);
    printf("   Fragmentacion externa: %.2f%% (%d huecos, mayor hueco %d, libres %d)\n", p, h, m, l);
}

static void estadisticas(void) {
    int l, h, m; double p;
    fragmentacion(&l, &h, &m, &p);
    printf("\n Resultado %s\n", nombre_modo());
    printf("Bloques totales:          %d\n", n_bloques);
    printf("Bloques usados:           %d\n", bloques_usados);
    printf("Utilizacion del disco:    %.2f%%\n", 100.0 * bloques_usados / n_bloques);
    printf("Archivos creados:         %d\n", n_creados);
    printf("Archivos eliminados:      %d\n", n_eliminados);
    printf("Archivos activos:         %d\n", n_activos);
    printf("Fragmentacion externa:    %.2f%% (%d huecos, mayor hueco %d bloques, %d libres)\n", p, h, m, l);
    if (n_accesos)
        printf("Promedio de accesos:      %.2f (en %ld busquedas)\n", (double)total_accesos / n_accesos, n_accesos);
    else
        printf("Promedio de accesos:      n/a (no hubo busquedas)\n");
}

int main(int argc, char **argv) {
    long disco_mb, bloque_kb, min_kb, max_kb;
    char buf[64];
    int velocidad = argc > 1 ? atoi(argv[1]) : 1;
    if (velocidad < 1) velocidad = 1;

    printf("Tamano del disco (MB): ");       if (scanf("%ld", &disco_mb) != 1) return 1;
    printf("Tamano del bloque (KB): ");      if (scanf("%ld", &bloque_kb) != 1) return 1;
    printf("Mecanismos \n 1: contigua \n 2: enlazada \n 3: indexada ");
    if (scanf("%63s", buf) != 1) return 1;
    printf("Tamano minimo de archivo (KB): "); if (scanf("%ld", &min_kb) != 1) return 1;
    printf("Tamano maximo de archivo (KB): "); if (scanf("%ld", &max_kb) != 1) return 1;

    if (!strcmp(buf, "1")) modo = CONTIGUA;
    else if (!strcmp(buf, "2")) modo = ENLAZADA;
    else if (!strcmp(buf, "3")) modo = INDEXADA;
    else { fprintf(stderr, "Mecanismo invalido.\n"); return 1; }

    if (disco_mb < 1 || bloque_kb < 1 || min_kb < 1 || max_kb < min_kb ||
        bloque_kb > disco_mb * 1024) {
        fprintf(stderr, "Parametros invalidos.\n"); return 1;
    }

    bloque_bytes = bloque_kb * 1024;
    n_bloques = (int)(disco_mb * 1024 / bloque_kb);
    owner = malloc(sizeof(int) * n_bloques);
    for (int i = 0; i < n_bloques; i++) owner[i] = LIBRE;
    archivos = calloc(n_bloques + 2, sizeof(Archivo));
    srand((unsigned)time(NULL));

    printf("\nDisco: %d bloques de %ld KB | modo %s | archivos %ld-%ld KB\n\n",
           n_bloques, bloque_kb, nombre_modo(), min_kb, max_kb);

    for (int t = 1; ; t++) {
        usleep(1000000 / velocidad);
        if (t % 2 == 0 && crear_archivo(min_kb, max_kb, t) != 0) break;
        if (t >= 30 && t % 5 == 0) {
            eliminar_aleatorio(t);
            acceder_aleatorio(t);
        }
    }

    estadisticas();
    for (int i = 0; i < n_creados; i++) free(archivos[i].bloques);
    free(archivos); free(owner);
    return 0;
}
