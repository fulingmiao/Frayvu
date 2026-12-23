<p align="center">
  <img src="../.github/assets/cover-global.webp" width="100%" alt="WinkNya · Registrazione dello schermo e interpolazione dei fotogrammi in due app leggere per Windows">
</p>

<p align="center">
  <a href="../README.md">简体中文</a> · <a href="README.zh-TW.md">繁體中文</a> · <a href="README.en.md">English</a> · <a href="README.ja.md">日本語</a> · <a href="README.ko.md">한국어</a>&nbsp;·&nbsp;<a href="README.fr.md">Français</a><br>
  <a href="README.de.md">Deutsch</a> · <a href="README.es.md">Español</a> · <a href="README.pt-BR.md">Português&nbsp;(Brasil)</a> · <a href="README.ru.md">Русский</a> · <strong>Italiano</strong> · <a href="README.id.md">Bahasa&nbsp;Indonesia</a>
</p>

<p align="center">
  <strong>Registrazione dello schermo e interpolazione dei fotogrammi in due app leggere per Windows</strong><br>
  Una scorciatoia per avviare e fermare · Installazioni separate · Elaborazione sul tuo PC
</p>

<p align="center">
  <a href="https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.msi"><img src="../.github/assets/i18n/it/download-recorder.svg" width="328" alt="Scarica WinkNya · WinkNya 1.11.0 · 3.95 MiB"></a>
  <a href="https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.msi"><img src="../.github/assets/i18n/it/download-live.svg" width="328" alt="Scarica Live · WinkNya Live 1.4.0 · 624 KiB"></a>
</p>

<p align="center">
  Windows 10/11 x64 · <a href="https://github.com/fulingmiao/WinkNya/releases/tag/v1.11.0">Note di rilascio</a> · <a href="https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml">Invia un commento</a>
</p>

**Interfaccia in 12 lingue**

Per impostazione predefinita entrambe le app usano la lingua di visualizzazione di Windows. Apri **Impostazioni**, seleziona il globo in alto e scegli una lingua. La modifica è immediata e ogni app ricorda la propria scelta. Per tornare alla lingua di Windows scegli **Come il sistema**.

[WinkNya · Impostazioni](../.github/assets/i18n/it/recorder-settings.png) · [WinkNya Live · Impostazioni](../.github/assets/i18n/it/live-settings.png) · [Interfaccia in 12 lingue](../.github/assets/i18n/en/languages.png)

<p align="center">
  <a href="../.github/assets/i18n/it/recorder.png"><img src="../.github/assets/i18n/it/recorder.png" width="41%" alt="WinkNya · Italiano"></a>
  <a href="../.github/assets/i18n/it/live.png"><img src="../.github/assets/i18n/it/live.png" width="55%" alt="WinkNya Live · Italiano"></a>
</p>

## <img src="../.github/assets/recorder.svg" width="28" align="absmiddle" alt=""> WinkNya · Registra subito, scegli dopo dove fare zoom

Seleziona uno schermo, una finestra o un’area. Premi <kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Alt</kbd>&nbsp;+&nbsp;<kbd>R</kbd> per avviare o fermare la registrazione. Puoi attivare separatamente audio del sistema, microfono e webcam.

- Prima di registrare, lascia attivo **Modifica dopo · Salva cursore**. Nell’editor seleziona un clic sulla sequenza temporale e scegli **Zoom sul clic**. Puoi importare un cursore, regolare gli effetti dei clic, oscurare una zona o cambiare lo sfondo.
- Apri la lavagna per annotare immagini, PDF, presentazioni PowerPoint o documenti Word. Per impostazione predefinita viene registrata solo la lavagna.
- Registra a 30 fps e seleziona **60 fps → Interpola ed esporta** per salvare una copia più fluida. L’originale resta intatto. Per un MP4 esistente scegli **Più FPS** nella schermata iniziale.

## <img src="../.github/assets/live.svg" width="28" align="absmiddle" alt=""> WinkNya Live · Giochi e video più fluidi in tempo reale

Se il gioco gira a 30 fps su un monitor a 60 Hz, prova **Fattore fisso → 2× → Auto**. Torna al gioco in finestra o senza bordi e premi <kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Alt</kbd>&nbsp;+&nbsp;<kbd>G</kbd> per attivare o disattivare Live. I fotogrammi aggiuntivi compaiono sullo schermo senza salvare un video.

- Scegli 2×, 3×, 4× o **FPS desiderati**. Se il PC ha più GPU, puoi sceglierne una per l’interpolazione e salvare un profilo per ogni app.
- Per l’arresto di emergenza premi <kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Shift</kbd>&nbsp;+&nbsp;<kbd>End</kbd>. La generazione di fotogrammi aumenta la latenza e può lasciare scie nei movimenti rapidi della visuale. Il risultato dipende dalla frequenza del monitor e dal carico della GPU.

## Installazione su Windows

È necessario Windows 10 dalla versione 2004 o Windows 11 a 64 bit, con Windows Graphics Capture e Direct3D 11. Il motore integrato funziona senza modelli aggiuntivi o Lossless Scaling.

| Windows x64 · MSI | Note di rilascio · Verifica |
| --- | --- |
| [**WinkNya**](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.msi) · 3.95 MiB | [1.11.0](https://github.com/fulingmiao/WinkNya/releases/tag/v1.11.0) · [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.sha256) |
| [**WinkNya Live**](https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.msi) · 624 KiB | [1.4.0](https://github.com/fulingmiao/WinkNya/releases/tag/live-v1.4.0) · [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.sha256) |

I pacchetti non sono firmati. Prima di installarli confronta l’hash SHA-256 con quello indicato nel file di verifica.

Chiudi la versione precedente ed esegui il file MSI con lo stesso account Windows. Le registrazioni, i progetti, le scorciatoie e i profili di Live vengono conservati.

Il programma di installazione è in cinese semplificato. Seleziona **安装** (Installa), poi **完成** (Fine). Apri l’app dal menu Start.

<details>
<summary><strong>Domande frequenti</strong></summary>

**Dove trovo le registrazioni?** Il percorso iniziale è Video → WinkNya. Gli aggiornamenti mantengono il percorso precedente. Aprilo con la cartella nella schermata iniziale. I file sono organizzati per modalità, contenuto e data. Puoi nascondere i titoli delle finestre nelle impostazioni di salvataggio.

**Quale formato scelgo?** H.264 è il formato predefinito per facilitare la condivisione. Puoi anche registrare ed esportare in HEVC e AV1. Per l’interpolazione scegli un valore tra 24 e 240 fps, superiore alla frequenza del video originale.

**Posso riprodurre le animazioni delle diapositive?** La lavagna mostra pagine statiche. I vecchi formati PPT e DOC richiedono la relativa app di Office. Per le impaginazioni complesse usa un PDF. Per le animazioni registra la finestra della presentazione.

</details>

<details>
<summary><strong>Codice sorgente e risorse per lo sviluppo</strong></summary>

L’archivio completo include i sorgenti di cinque dipendenze multimediali. Le guide alla compilazione e i resoconti dettagliati dei test sono in cinese.

[WinkNya-1.11.0-source.zip](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-source.zip) · [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-source.sha256)

- **WinkNya 1.11.0** · [Compilazione](../outputs/QingFrame/README.md#编译和打包) · [Test](../outputs/QingFrame/docs/测试记录.md)
- **WinkNya Live 1.4.0** · [Compilazione](../outputs/FrayvuLive/README.md#构建与测试) · [Test](../outputs/FrayvuLive/docs/验证记录.md)

[Guida all’uso (简体中文)](../outputs/使用说明.md) · [GitHub Releases](https://github.com/fulingmiao/WinkNya/releases)

</details>

## Invia un commento

[WinkNya](https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml&build=WinkNya%201.11.0&title=%5BWinkNya%5D%20) · [WinkNya Live](https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml&build=WinkNya%20Live%201.4.0&title=%5BWinkNya%20Live%5D%20) · [Leggi le segnalazioni](https://github.com/fulingmiao/WinkNya/issues)

Scegli **Feedback** in una delle app per aprire GitHub con il nome del prodotto e la versione già compilati. **Le segnalazioni sono pubbliche.** Nascondi i dati privati nelle schermate che condividi. WinkNya non allega automaticamente registrazioni, log, progetti o informazioni sul dispositivo.

<p align="center">
  Coautori · <a href="https://github.com/fulingmiao">fulingmiao</a> &amp; <a href="https://github.com/converyleuze673-hue">laoya</a>
</p>
