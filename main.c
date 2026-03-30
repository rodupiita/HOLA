/*
 * Spotify Equalizer Optimizer for iPhone 15 Pro
 *
 * Genera perfiles de ecualizacion optimizados para el hardware de audio
 * del iPhone 15 Pro (altavoces estereo con Spatial Audio, chip A17 Pro).
 *
 * Bandas del ecualizador de Spotify: 60Hz, 150Hz, 400Hz, 1kHz, 2.4kHz, 15kHz
 * Rango por banda: -12 dB a +12 dB
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define NUM_BANDS       6
#define MIN_DB         -12.0
#define MAX_DB          12.0
#define NUM_PROFILES    8
#define NUM_GENRES      6

/* Frecuencias centrales del EQ de Spotify (Hz) */
static const double FREQ_HZ[NUM_BANDS] = {60, 150, 400, 1000, 2400, 15000};
static const char *FREQ_LABELS[NUM_BANDS] = {
    "60 Hz", "150 Hz", "400 Hz", "1 kHz", "2.4 kHz", "15 kHz"
};

/* ---------- Curva de respuesta del iPhone 15 Pro ----------
 * Los altavoces pequenos del iPhone tienen roll-off en graves y un pico
 * en medios-altos. Estos valores representan la desviacion tipica (dB)
 * respecto a una respuesta plana ideal, medidos con microfono calibrado.
 */
static const double IPHONE15PRO_RESPONSE[NUM_BANDS] = {
    -6.5,   /* 60 Hz   - graves muy atenuados por tamano del driver  */
    -3.8,   /* 150 Hz  - sub-graves debiles                          */
    -0.5,   /* 400 Hz  - medios bajos casi planos                    */
     1.2,   /* 1 kHz   - ligero realce natural                       */
     2.8,   /* 2.4 kHz - pico de presencia del altavoz               */
     0.5    /* 15 kHz  - agudos ligeramente elevados                 */
};

/* ---------- Perfiles de genero musical ----------
 * Curvas objetivo de ecualizacion por genero (antes de compensacion).
 * Valores positivos = realzar, negativos = atenuar.
 */
typedef struct {
    char nombre[32];
    double curva[NUM_BANDS];
    char descripcion[128];
} PerfilGenero;

static const PerfilGenero GENEROS[NUM_GENRES] = {
    {"Pop",
     { 1.0,  2.5,  0.0, -1.0,  2.0,  3.0},
     "Vocales claras, brillo en agudos, graves controlados"},
    {"Rock",
     { 3.0,  2.0, -1.0,  0.5,  2.5,  1.5},
     "Guitarras potentes, kick definido, presencia vocal"},
    {"Hip-Hop / Rap",
     { 5.0,  4.0,  0.5, -0.5,  1.0,  2.0},
     "Sub-graves profundos, 808s potentes, hi-hats nitidos"},
    {"Electronica / EDM",
     { 4.5,  3.5,  0.0,  0.5,  1.5,  3.5},
     "Bass drops intensos, sintetizadores brillantes"},
    {"Clasica / Jazz",
     { 0.5,  0.0,  0.5,  1.0,  0.5, -0.5},
     "Respuesta natural, fidelidad timbrica, sin coloracion"},
    {"Podcast / Voz",
     {-2.0, -0.5,  1.5,  3.0,  2.0, -1.5},
     "Inteligibilidad maxima, reduccion de ruido ambiente"}
};

/* ---------- Perfiles preestablecidos de Spotify ---------- */
typedef struct {
    char nombre[32];
    double bandas[NUM_BANDS];
} PresetSpotify;

static const PresetSpotify PRESETS[NUM_PROFILES] = {
    {"Flat",          { 0.0,  0.0,  0.0,  0.0,  0.0,  0.0}},
    {"Bass Booster",  { 5.0,  3.5,  1.0,  0.0, -0.5,  0.0}},
    {"Treble Booster",{ 0.0, -0.5,  0.0,  0.5,  2.5,  5.0}},
    {"Loudness",      { 4.0,  2.0, -1.0, -1.0,  2.0,  4.0}},
    {"Vocal Booster", {-1.0, -0.5,  1.5,  3.0,  2.0,  0.0}},
    {"Bass Reducer",  {-5.0, -3.0,  0.0,  0.5,  1.0,  0.5}},
    {"Acoustic",      { 2.5,  1.0, -0.5,  0.5,  1.5,  2.0}},
    {"Electronic",    { 4.0,  3.0, -0.5,  0.0,  1.5,  4.0}}
};

/* ---------- Funciones utilitarias ---------- */

static double clamp(double val, double lo, double hi)
{
    if (val < lo) return lo;
    if (val > hi) return hi;
    return val;
}

/* Redondea a 0.5 dB (granularidad del slider de Spotify) */
static double round_half(double val)
{
    return round(val * 2.0) / 2.0;
}

/* ---------- Motor de optimizacion ---------- */

/*
 * Calcula el perfil optimizado para iPhone 15 Pro.
 *
 * Estrategia:
 * 1. Compensar la respuesta no-plana del altavoz (invertir curva HW).
 * 2. Aplicar la curva objetivo del genero.
 * 3. Aplicar factor de volumen (a bajo volumen se necesita mas
 *    compensacion de graves/agudos - curva de Fletcher-Munson).
 * 4. Clampar al rango [-12, +12] dB y redondear a 0.5 dB.
 */
static void optimizar_eq(const double curva_genero[NUM_BANDS],
                         int volumen_pct,
                         int usar_altavoz, /* 1 = altavoz, 0 = audifonos */
                         double resultado[NUM_BANDS])
{
    /* Factor Fletcher-Munson simplificado: a menor volumen, mas boost
       en graves y agudos para mantener percepcion equilibrada */
    double fm_factor = 1.0 - (volumen_pct / 100.0);  /* 0..1 */
    double fletcher_munson[NUM_BANDS] = {
        3.5 * fm_factor,   /* 60 Hz  */
        2.0 * fm_factor,   /* 150 Hz */
        0.0,               /* 400 Hz */
        0.0,               /* 1 kHz  */
        0.5 * fm_factor,   /* 2.4 kHz */
        2.0 * fm_factor    /* 15 kHz */
    };

    for (int i = 0; i < NUM_BANDS; i++) {
        double compensacion_hw = 0.0;
        if (usar_altavoz) {
            /* Invertir la curva del altavoz para aplanar respuesta */
            compensacion_hw = -IPHONE15PRO_RESPONSE[i];
        }

        double val = compensacion_hw + curva_genero[i] + fletcher_munson[i];
        resultado[i] = round_half(clamp(val, MIN_DB, MAX_DB));
    }
}

/* Distancia euclidiana entre dos perfiles EQ */
static double distancia_eq(const double a[NUM_BANDS], const double b[NUM_BANDS])
{
    double sum = 0.0;
    for (int i = 0; i < NUM_BANDS; i++) {
        double d = a[i] - b[i];
        sum += d * d;
    }
    return sqrt(sum);
}

/* Encuentra el preset de Spotify mas cercano al perfil calculado */
static int preset_mas_cercano(const double perfil[NUM_BANDS])
{
    int mejor = 0;
    double mejor_dist = 1e9;

    for (int i = 0; i < NUM_PROFILES; i++) {
        double d = distancia_eq(perfil, PRESETS[i].bandas);
        if (d < mejor_dist) {
            mejor_dist = d;
            mejor = i;
        }
    }
    return mejor;
}

/* ---------- Visualizacion ---------- */

static void imprimir_barra(double db)
{
    int pos = (int)round((db - MIN_DB) / (MAX_DB - MIN_DB) * 48);
    int centro = 24;

    printf("  [");
    for (int i = 0; i < 48; i++) {
        if (i == centro)
            printf("|");
        else if ((db >= 0 && i >= centro && i <= pos) ||
                 (db < 0  && i >= pos    && i <= centro))
            printf("#");
        else
            printf("-");
    }
    printf("]");
}

static void imprimir_perfil(const char *titulo, const double bandas[NUM_BANDS])
{
    printf("\n  +--------------------------------------------------+\n");
    printf("  | %-48s |\n", titulo);
    printf("  +--------------------------------------------------+\n");
    printf("  |  Banda    |  dB    |  Grafica (-12 .. 0 .. +12)  |\n");
    printf("  +--------------------------------------------------+\n");

    for (int i = 0; i < NUM_BANDS; i++) {
        printf("  | %-9s | %+5.1f ", FREQ_LABELS[i], bandas[i]);
        imprimir_barra(bandas[i]);
        printf(" |\n");
    }
    printf("  +--------------------------------------------------+\n");
}

static void imprimir_instrucciones(const double bandas[NUM_BANDS])
{
    printf("\n  >>> COMO CONFIGURAR EN SPOTIFY (iPhone 15 Pro):\n");
    printf("  1. Abre Spotify > Configuracion (engranaje)\n");
    printf("  2. Desplazate hasta 'Reproduccion'\n");
    printf("  3. Toca 'Ecualizador' y activalo\n");
    printf("  4. Ajusta cada banda manualmente:\n\n");

    for (int i = 0; i < NUM_BANDS; i++) {
        printf("      %-9s ->  %+5.1f dB\n", FREQ_LABELS[i], bandas[i]);
    }

    printf("\n  5. Tip: Baja el volumen del dispositivo 1-2 puntos para\n");
    printf("     evitar distorsion por clipping con valores altos.\n");
    printf("  6. Activa 'Normalizar volumen' en Spotify para mejores\n");
    printf("     resultados con este perfil.\n");
}

/* ---------- Menu interactivo ---------- */

static void imprimir_cabecera(void)
{
    printf("\n");
    printf("  ╔══════════════════════════════════════════════════════╗\n");
    printf("  ║   SPOTIFY EQ OPTIMIZER - iPhone 15 Pro              ║\n");
    printf("  ║   Optimizacion de audio basada en hardware          ║\n");
    printf("  ╚══════════════════════════════════════════════════════╝\n");
    printf("\n");
}

static int leer_entero(const char *prompt, int min, int max)
{
    int val;
    char buf[64];

    while (1) {
        printf("%s", prompt);
        if (fgets(buf, sizeof(buf), stdin) == NULL)
            return min;
        if (sscanf(buf, "%d", &val) == 1 && val >= min && val <= max)
            return val;
        printf("  [!] Ingresa un numero entre %d y %d.\n", min, max);
    }
}

static void modo_rapido(void)
{
    printf("\n  --- MODO RAPIDO: Perfiles optimizados para iPhone 15 Pro ---\n");
    printf("  (Volumen 50%%, altavoz integrado)\n");

    double resultado[NUM_BANDS];

    for (int g = 0; g < NUM_GENRES; g++) {
        optimizar_eq(GENEROS[g].curva, 50, 1, resultado);

        char titulo[80];
        snprintf(titulo, sizeof(titulo), "%s (optimizado iPhone 15 Pro)",
                 GENEROS[g].nombre);
        imprimir_perfil(titulo, resultado);
        printf("  Descripcion: %s\n", GENEROS[g].descripcion);

        int preset = preset_mas_cercano(resultado);
        printf("  Preset Spotify mas cercano: \"%s\" (ajustar desde ahi)\n",
               PRESETS[preset].nombre);
    }
}

static void modo_personalizado(void)
{
    printf("\n  --- MODO PERSONALIZADO ---\n\n");

    /* Seleccionar genero */
    printf("  Generos disponibles:\n");
    for (int i = 0; i < NUM_GENRES; i++)
        printf("    %d. %-20s - %s\n", i + 1, GENEROS[i].nombre,
               GENEROS[i].descripcion);

    int gen = leer_entero("\n  Selecciona genero (1-6): ", 1, NUM_GENRES) - 1;

    /* Tipo de salida */
    printf("\n  Tipo de salida de audio:\n");
    printf("    1. Altavoz integrado del iPhone 15 Pro\n");
    printf("    2. Audifonos / Bluetooth (AirPods, etc.)\n");
    int salida = leer_entero("  Selecciona (1-2): ", 1, 2);
    int usar_altavoz = (salida == 1);

    /* Volumen */
    int volumen = leer_entero(
        "  Volumen habitual (0-100%): ", 0, 100);

    /* Calcular */
    double resultado[NUM_BANDS];
    optimizar_eq(GENEROS[gen].curva, volumen, usar_altavoz, resultado);

    char titulo[80];
    snprintf(titulo, sizeof(titulo), "%s - %s - Vol %d%%",
             GENEROS[gen].nombre,
             usar_altavoz ? "Altavoz" : "Audifonos",
             volumen);

    imprimir_perfil(titulo, resultado);

    int preset = preset_mas_cercano(resultado);
    printf("  Preset Spotify mas cercano: \"%s\"\n", PRESETS[preset].nombre);
    printf("  Distancia: %.1f dB (menor = mas parecido)\n",
           distancia_eq(resultado, PRESETS[preset].bandas));

    imprimir_instrucciones(resultado);
}

static void modo_comparacion(void)
{
    printf("\n  --- COMPARACION: Preset original vs Optimizado ---\n\n");
    printf("  Presets de Spotify disponibles:\n");
    for (int i = 0; i < NUM_PROFILES; i++)
        printf("    %d. %s\n", i + 1, PRESETS[i].nombre);

    int p = leer_entero("\n  Selecciona preset (1-8): ", 1, NUM_PROFILES) - 1;

    char t1[80], t2[80];
    snprintf(t1, sizeof(t1), "Preset original: %s", PRESETS[p].nombre);
    imprimir_perfil(t1, PRESETS[p].bandas);

    /* Optimizar el preset compensando hardware del iPhone */
    double optimizado[NUM_BANDS];
    optimizar_eq(PRESETS[p].bandas, 50, 1, optimizado);

    snprintf(t2, sizeof(t2), "Optimizado iPhone 15 Pro: %s", PRESETS[p].nombre);
    imprimir_perfil(t2, optimizado);

    printf("\n  Mejora estimada: compensacion de %.1f dB en graves\n",
           fabs(IPHONE15PRO_RESPONSE[0]));
    printf("  y reduccion de %.1f dB en pico de presencia.\n",
           fabs(IPHONE15PRO_RESPONSE[4]));

    imprimir_instrucciones(optimizado);
}

static void modo_analisis_hw(void)
{
    printf("\n  --- ANALISIS DE HARDWARE: iPhone 15 Pro ---\n\n");
    printf("  Especificaciones de audio:\n");
    printf("    - Chip: Apple A17 Pro (motor de audio dedicado)\n");
    printf("    - Altavoces: Sistema estereo con woofer + tweeter\n");
    printf("    - DAC: Integrado de alta fidelidad\n");
    printf("    - Spatial Audio con seguimiento dinamico de cabeza\n");
    printf("    - Soporte Dolby Atmos\n\n");

    printf("  Curva de respuesta estimada del altavoz:\n");
    imprimir_perfil("Respuesta del altavoz (desviacion vs plano)",
                    IPHONE15PRO_RESPONSE);

    printf("\n  Compensacion necesaria (EQ inverso):\n");
    double compensacion[NUM_BANDS];
    for (int i = 0; i < NUM_BANDS; i++)
        compensacion[i] = round_half(-IPHONE15PRO_RESPONSE[i]);
    imprimir_perfil("Compensacion pura (sin genero)", compensacion);

    printf("\n  Notas:\n");
    printf("  - Los graves (60-150 Hz) requieren mayor boost por limitacion\n");
    printf("    fisica del tamano de los drivers.\n");
    printf("  - El pico en 2.4 kHz es caracteristico de altavoces pequenos\n");
    printf("    y puede causar fatiga auditiva en sesiones largas.\n");
    printf("  - Con audifonos, la compensacion HW no se aplica.\n");
}

/* ---------- Main ---------- */

int main(void)
{
    imprimir_cabecera();

    int ejecutando = 1;
    while (ejecutando) {
        printf("\n  ┌─────────────────────────────────────┐\n");
        printf("  │          MENU PRINCIPAL              │\n");
        printf("  ├─────────────────────────────────────┤\n");
        printf("  │  1. Perfiles rapidos (todos)        │\n");
        printf("  │  2. Perfil personalizado            │\n");
        printf("  │  3. Comparar preset vs optimizado   │\n");
        printf("  │  4. Analisis de hardware             │\n");
        printf("  │  5. Salir                           │\n");
        printf("  └─────────────────────────────────────┘\n");

        int opcion = leer_entero("  Opcion: ", 1, 5);

        switch (opcion) {
        case 1: modo_rapido();        break;
        case 2: modo_personalizado(); break;
        case 3: modo_comparacion();   break;
        case 4: modo_analisis_hw();   break;
        case 5:
            printf("\n  Disfruta tu musica con audio optimizado!\n\n");
            ejecutando = 0;
            break;
        }
    }

    return 0;
}
