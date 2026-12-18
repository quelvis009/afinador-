# Afinador de Voces (VST3)

Plugin de afinación de voces **offline** (no en tiempo real) con armonizador, para Windows + FL Studio y cualquier DAW que cargue VST3.

## 1. Compilar en GitHub (una sola vez)
1. Crea un repositorio en GitHub (puede ser privado).
2. Sube **todo el contenido de esta carpeta**, incluida la carpeta oculta `.github`
   (en la web: *Add file → Upload files* y arrastra las carpetas `.github`, `Source`, `Tests` y los archivos sueltos).
3. Entra en la pestaña **Actions**. Verás “Compilar VST3” ejecutándose (tarda ~10-15 min la primera vez).
4. Cuando termine en verde, abre esa ejecución y descarga **AfinadorVoces-VST3-Windows** (sección *Artifacts*).
5. Descomprime y copia la carpeta **`Afinador de Voces.vst3`** a `C:\Program Files\Common Files\VST3`.
6. En FL Studio: *Options → Manage plugins → Find installed plugins*.

Si sale un error rojo, copia el texto del error y pásamelo.

## 2. Cómo se usa
1. Pon el plugin como efecto en la pista de la voz.
2. **Transferir**: pulsa el botón (o déjalo activado «Transferir al cargar») y reproduce la canción de principio a fin; al detener, el plugin analiza la voz.
3. Elige tonalidad y escala, pulsa **Auto-afinar** y retoca nota a nota con las herramientas.
4. Reproduce: el plugin saca la voz ya afinada, sincronizada con el tiempo del proyecto, más las armonías.
5. Si cambias el audio de la pista, vuelve a pulsar **Transferir**.

El proyecto guarda el audio transferido y las ediciones dentro del propio proyecto del DAW.

## 3. Atajos
| Tecla | Herramienta | Tecla | Herramienta |
|---|---|---|---|
| V | Desplazamiento | G | Amplitud (volumen) |
| A | Afinación (ajusta a la escala) | D | Fundido (mitad izq. = entrada, der. = salida) |
| M | Modulación de afinación | T | Alargar / acortar (arrastrar el borde) |
| F | Fluctuación de afinación | R | Cortar final |
| B | Vibrato | C | Cortar / separar nota |
| O | Formantes | L | Lápiz (dibuja el tono) |
| E / Supr | Borrar (silenciar) | Z / X | Ampliar / Reducir |
| H | Ajustar vista | Ctrl+Z | Deshacer |
| Ctrl+Alt+Z | Rehacer | Doble clic en nota | Restablecer nota |

**Alt (o Shift) + arrastrar con Desplazamiento (V):** mueve la nota libremente, sin saltos de semitono y también hacia los lados (en el tiempo). Sin Alt, el tono salta de semitono en semitono.
**Escuchar nota:** al arrastrar o pulsar una nota con Desplazamiento, Afinación o Lápiz suena un tono de referencia en el tono objetivo (se puede apagar en «Escuchar nota al editar»).
**Barra espaciadora:** se reenvía al DAW para reproducir / pausar aunque el cursor esté dentro del plugin.

Rueda: desplazar tonos · Shift+rueda: desplazar tiempo · Ctrl+rueda: zoom · clic derecho/central y arrastrar: mover la vista.

## 4. Límites
- Máximo 5 minutos de audio transferido por instancia.
- Pensado para voces solistas (una sola línea melódica).
- JUCE se distribuye bajo AGPLv3 o licencia comercial: para vender el plugin sin publicar el código necesitas la licencia comercial de JUCE.
