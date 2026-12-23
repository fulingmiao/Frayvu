<p align="center">
  <img src="../.github/assets/cover-global.webp" width="100%" alt="WinkNya · Grabación de pantalla e interpolación de vídeo en dos aplicaciones ligeras para Windows">
</p>

<p align="center">
  <a href="../README.md">简体中文</a> · <a href="README.zh-TW.md">繁體中文</a> · <a href="README.en.md">English</a> · <a href="README.ja.md">日本語</a> · <a href="README.ko.md">한국어</a>&nbsp;·&nbsp;<a href="README.fr.md">Français</a><br>
  <a href="README.de.md">Deutsch</a> · <strong>Español</strong> · <a href="README.pt-BR.md">Português&nbsp;(Brasil)</a> · <a href="README.ru.md">Русский</a> · <a href="README.it.md">Italiano</a> · <a href="README.id.md">Bahasa&nbsp;Indonesia</a>
</p>

<p align="center">
  <strong>Grabación de pantalla e interpolación de vídeo en dos aplicaciones ligeras para Windows</strong><br>
  Un atajo para iniciar y detener · Instalación independiente · Procesamiento local
</p>

<p align="center">
  <a href="https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.msi"><img src="../.github/assets/i18n/es/download-recorder.svg" width="328" alt="Descargar grabador · WinkNya 1.11.0 · 3.95 MiB"></a>
  <a href="https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.msi"><img src="../.github/assets/i18n/es/download-live.svg" width="328" alt="Descargar Live · WinkNya Live 1.4.0 · 624 KiB"></a>
</p>

<p align="center">
  Windows 10/11 x64 · <a href="https://github.com/fulingmiao/WinkNya/releases/tag/v1.11.0">Novedades</a> · <a href="https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml">Enviar comentarios</a>
</p>

**Interfaz en 12 idiomas**

Las dos aplicaciones usan el idioma de Windows de forma predeterminada. Abre **Ajustes**, pulsa el globo de la parte superior y elige un idioma. El cambio es inmediato y se guarda por separado en cada aplicación. Elige **Sistema** para volver al idioma de Windows.

[WinkNya · Ajustes](../.github/assets/i18n/es/recorder-settings.png) · [WinkNya Live · Ajustes](../.github/assets/i18n/es/live-settings.png) · [Interfaz en 12 idiomas](../.github/assets/i18n/en/languages.png)

<p align="center">
  <a href="../.github/assets/i18n/es/recorder.png"><img src="../.github/assets/i18n/es/recorder.png" width="41%" alt="WinkNya · Español"></a>
  <a href="../.github/assets/i18n/es/live.png"><img src="../.github/assets/i18n/es/live.png" width="55%" alt="WinkNya Live · Español"></a>
</p>

## <img src="../.github/assets/recorder.svg" width="28" align="absmiddle" alt=""> WinkNya · Graba primero y elige después qué ampliar

Selecciona una pantalla, ventana o área y pulsa <kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Alt</kbd>&nbsp;+&nbsp;<kbd>R</kbd> para iniciar o detener la grabación. Puedes activar por separado el audio del sistema, el micrófono y la cámara.

- Antes de grabar, deja activa la opción **Editar luego · Guardar cursor**. En el editor, selecciona un clic en la línea de tiempo y pulsa **Ampliar clic**. También puedes importar un cursor, cambiar los efectos de clic, ocultar una zona o sustituir el fondo.
- Importa imágenes, PDF y documentos de PowerPoint o Word a la pizarra para hacer anotaciones página a página. Por defecto, solo se graba la pizarra.
- Graba a 30 fps y selecciona **60 fps → Interpolar y exportar** para guardar una copia más fluida y conservar el original. Si ya tienes un MP4, ábrelo con **Subir FPS** en la pantalla principal.

## <img src="../.github/assets/live.svg" width="28" align="absmiddle" alt=""> WinkNya Live · Juegos y vídeos más fluidos en tiempo real

Para jugar a 30 fps en un monitor de 60 Hz, prueba **Multiplicador fijo → 2× → Auto**. Vuelve al juego en modo ventana o sin bordes y pulsa <kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Alt</kbd>&nbsp;+&nbsp;<kbd>G</kbd> para activar o detener Live. Los fotogramas adicionales se muestran sin guardar ningún vídeo.

- Elige 2×, 3×, 4× o **FPS objetivo**. En equipos con varias GPU puedes asignar una a la interpolación y guardar un perfil para cada aplicación.
- Pulsa <kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Shift</kbd>&nbsp;+&nbsp;<kbd>End</kbd> para una parada de emergencia. La interpolación añade latencia y puede dejar estelas en los giros rápidos. El resultado depende del refresco del monitor y de la carga de la GPU.

## Instalación en Windows

Requiere Windows 10 versión 2004 o posterior o Windows 11 de 64 bits, Windows Graphics Capture y Direct3D 11. El motor integrado funciona sin modelos adicionales ni Lossless Scaling.

| Windows x64 · MSI | Novedades · Verificación |
| --- | --- |
| [**WinkNya**](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.msi) · 3.95 MiB | [1.11.0](https://github.com/fulingmiao/WinkNya/releases/tag/v1.11.0) · [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.sha256) |
| [**WinkNya Live**](https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.msi) · 624 KiB | [1.4.0](https://github.com/fulingmiao/WinkNya/releases/tag/live-v1.4.0) · [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.sha256) |

Los instaladores no tienen firma digital. Antes de instalarlos, compara el valor SHA-256 con la suma de verificación enlazada.

Cierra la versión anterior y ejecuta el MSI con la misma cuenta de Windows. Se conservan las grabaciones, los proyectos, los atajos y los perfiles de Live.

El instalador está en chino simplificado. Pulsa **安装** (Instalar) y luego **完成** (Finalizar). Abre la aplicación desde el menú Inicio.

<details>
<summary><strong>Preguntas frecuentes</strong></summary>

**¿Dónde están mis grabaciones?** La carpeta predeterminada es Vídeos → WinkNya. Las actualizaciones mantienen la ubicación anterior. Ábrela desde la parte inferior de la pantalla principal. Los archivos se organizan por modo, contenido y fecha. Puedes ocultar los títulos de ventana en los ajustes de almacenamiento.

**¿Qué formato elijo?** H.264 es la opción predeterminada para compartir. La grabación y la exportación también admiten HEVC y AV1. Para interpolar, elige entre 24 y 240 fps por encima de la tasa original.

**¿Se reproducen las animaciones de las diapositivas?** La pizarra muestra páginas estáticas. Los antiguos PPT y DOC requieren la aplicación de Office correspondiente. Convierte los diseños complejos a PDF o graba la ventana de presentación para mostrar las animaciones.

</details>

<details>
<summary><strong>Código fuente y desarrollo</strong></summary>

El archivo completo incluye el código de las cinco dependencias multimedia. Las guías de compilación y los informes de pruebas detallados están en chino.

[WinkNya-1.11.0-source.zip](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-source.zip) · [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-source.sha256)

- **WinkNya 1.11.0** · [Compilación](../outputs/QingFrame/README.md#编译和打包) · [Pruebas](../outputs/QingFrame/docs/测试记录.md)
- **WinkNya Live 1.4.0** · [Compilación](../outputs/FrayvuLive/README.md#构建与测试) · [Pruebas](../outputs/FrayvuLive/docs/验证记录.md)

[Guía de uso (简体中文)](../outputs/使用说明.md) · [GitHub Releases](https://github.com/fulingmiao/WinkNya/releases)

</details>

## Enviar comentarios

[WinkNya](https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml&build=WinkNya%201.11.0&title=%5BWinkNya%5D%20) · [WinkNya Live](https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml&build=WinkNya%20Live%201.4.0&title=%5BWinkNya%20Live%5D%20) · [Ver incidencias](https://github.com/fulingmiao/WinkNya/issues)

Pulsa **Opinión** en cualquiera de las aplicaciones para abrir GitHub con el producto y la versión ya indicados. **Los mensajes son públicos.** Oculta los datos privados de tus capturas. No se adjuntan automáticamente grabaciones, registros, proyectos ni datos del equipo.

<p align="center">
  Coautores · <a href="https://github.com/fulingmiao">fulingmiao</a> &amp; <a href="https://github.com/converyleuze673-hue">laoya</a>
</p>
