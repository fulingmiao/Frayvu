<p align="center">
  <img src="../.github/assets/cover-global.webp" width="100%" alt="WinkNya · Gravação de tela e interpolação de quadros em dois aplicativos leves para Windows">
</p>

<p align="center">
  <a href="../README.md">简体中文</a> · <a href="README.zh-TW.md">繁體中文</a> · <a href="README.en.md">English</a> · <a href="README.ja.md">日本語</a> · <a href="README.ko.md">한국어</a>&nbsp;·&nbsp;<a href="README.fr.md">Français</a><br>
  <a href="README.de.md">Deutsch</a> · <a href="README.es.md">Español</a> · <strong>Português&nbsp;(Brasil)</strong> · <a href="README.ru.md">Русский</a> · <a href="README.it.md">Italiano</a> · <a href="README.id.md">Bahasa&nbsp;Indonesia</a>
</p>

<p align="center">
  <strong>Gravação de tela e interpolação de quadros em dois aplicativos leves para Windows</strong><br>
  Um atalho para iniciar e parar · Instale só o que precisar · Processamento no seu PC
</p>

<p align="center">
  <a href="https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.msi"><img src="../.github/assets/i18n/pt-BR/download-recorder.svg" width="328" alt="Baixar gravador · WinkNya 1.11.0 · 3.95 MiB"></a>
  <a href="https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.msi"><img src="../.github/assets/i18n/pt-BR/download-live.svg" width="328" alt="Baixar Live · WinkNya Live 1.4.0 · 624 KiB"></a>
</p>

<p align="center">
  Windows 10/11 x64 · <a href="https://github.com/fulingmiao/WinkNya/releases/tag/v1.11.0">Novidades</a> · <a href="https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml">Enviar comentários</a>
</p>

**Interface em 12 idiomas**

Os dois aplicativos usam o idioma do Windows por padrão. Abra **Configurações**, clique no globo no alto da janela e escolha um idioma. A mudança é imediata e cada aplicativo guarda sua própria escolha. Selecione **Padrão do sistema** para voltar ao idioma do Windows.

[WinkNya · Configurações](../.github/assets/i18n/pt-BR/recorder-settings.png) · [WinkNya Live · Configurações](../.github/assets/i18n/pt-BR/live-settings.png) · [Interface em 12 idiomas](../.github/assets/i18n/en/languages.png)

<p align="center">
  <a href="../.github/assets/i18n/pt-BR/recorder.png"><img src="../.github/assets/i18n/pt-BR/recorder.png" width="41%" alt="WinkNya · Português (Brasil)"></a>
  <a href="../.github/assets/i18n/pt-BR/live.png"><img src="../.github/assets/i18n/pt-BR/live.png" width="55%" alt="WinkNya Live · Português (Brasil)"></a>
</p>

## <img src="../.github/assets/recorder.svg" width="28" align="absmiddle" alt=""> WinkNya · Grave agora e escolha o zoom depois

Escolha uma tela, janela ou área e use <kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Alt</kbd>&nbsp;+&nbsp;<kbd>R</kbd> para iniciar ou parar a gravação. Ligue e desligue o áudio do sistema, o microfone e a câmera separadamente.

- Mantenha **Editar depois · Salvar cursor** ativo antes de gravar. No editor, selecione um clique na linha do tempo e escolha **Zoom no clique**. Você também pode importar um cursor, ajustar os efeitos de clique, ocultar uma área e trocar o fundo.
- Importe imagens, PDF e arquivos do PowerPoint ou Word no quadro branco para fazer anotações página por página. Por padrão, só o quadro é gravado.
- Grave a 30 fps e selecione **60 fps → Interpolar e exportar** para salvar uma cópia mais fluida sem alterar o original. Para abrir um MP4 existente, use **Mais FPS** na tela inicial.

## <img src="../.github/assets/live.svg" width="28" align="absmiddle" alt=""> WinkNya Live · Jogos e vídeos mais fluidos em tempo real

Para um jogo a 30 fps em um monitor de 60 Hz, experimente **Fator fixo → 2× → Auto**. Volte ao jogo no modo janela ou sem bordas e pressione <kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Alt</kbd>&nbsp;+&nbsp;<kbd>G</kbd> para iniciar ou parar o Live. Ele exibe os quadros extras sem salvar o vídeo.

- Selecione 2×, 3×, 4× ou **FPS desejado**. Em um PC com várias GPUs, escolha qual delas vai fazer a interpolação e guarde as opções em perfis por aplicativo.
- Use <kbd>Ctrl</kbd>&nbsp;+&nbsp;<kbd>Shift</kbd>&nbsp;+&nbsp;<kbd>End</kbd> para uma parada de emergência. A interpolação aumenta a latência e pode gerar rastros ao girar a câmera rapidamente. A taxa de atualização da tela e a carga da GPU afetam o resultado.

## Instalação no Windows

Requer Windows 10 versão 2004 ou posterior ou Windows 11 de 64 bits, Windows Graphics Capture e Direct3D 11. O mecanismo integrado funciona sem baixar modelos extras nem instalar o Lossless Scaling.

| Windows x64 · MSI | Novidades · Verificação |
| --- | --- |
| [**WinkNya**](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.msi) · 3.95 MiB | [1.11.0](https://github.com/fulingmiao/WinkNya/releases/tag/v1.11.0) · [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-x64.sha256) |
| [**WinkNya Live**](https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.msi) · 624 KiB | [1.4.0](https://github.com/fulingmiao/WinkNya/releases/tag/live-v1.4.0) · [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/live-v1.4.0/WinkNyaLive-1.4.0-x64.sha256) |

Os instaladores não têm assinatura digital. Antes de instalar, compare o valor SHA-256 com a soma de verificação disponível abaixo.

Feche a versão antiga e execute o MSI com a mesma conta do Windows. Suas gravações, projetos, atalhos e perfis do Live serão mantidos.

O instalador está em chinês simplificado. Clique em **安装** (Instalar) e depois em **完成** (Concluir). Abra o aplicativo pelo menu Iniciar.

<details>
<summary><strong>Perguntas frequentes</strong></summary>

**Onde ficam as gravações?** O local padrão é Vídeos → WinkNya. Atualizações mantêm a pasta anterior. Abra a pasta na parte inferior da tela inicial. Os arquivos são organizados por modo, assunto e data. Dá para ocultar o título das janelas nas configurações de armazenamento.

**Qual formato devo usar?** H.264 é o padrão para facilitar o compartilhamento. A gravação e a exportação também aceitam HEVC e AV1. Para interpolar, selecione de 24 a 240 fps com uma taxa acima da original.

**Os slides mostram animações?** O quadro exibe páginas estáticas. Arquivos PPT e DOC antigos exigem o respectivo aplicativo do Office. Para layouts complexos, prefira PDF. Para mostrar animações, grave a janela da apresentação.

</details>

<details>
<summary><strong>Código-fonte e desenvolvimento</strong></summary>

O pacote completo inclui o código das cinco dependências de mídia. Os guias de compilação e os relatórios detalhados de testes estão em chinês.

[WinkNya-1.11.0-source.zip](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-source.zip) · [SHA-256](https://github.com/fulingmiao/WinkNya/releases/download/v1.11.0/WinkNya-1.11.0-source.sha256)

- **WinkNya 1.11.0** · [Compilação](../outputs/QingFrame/README.md#编译和打包) · [Testes](../outputs/QingFrame/docs/测试记录.md)
- **WinkNya Live 1.4.0** · [Compilação](../outputs/FrayvuLive/README.md#构建与测试) · [Testes](../outputs/FrayvuLive/docs/验证记录.md)

[Guia de uso (简体中文)](../outputs/使用说明.md) · [GitHub Releases](https://github.com/fulingmiao/WinkNya/releases)

</details>

## Enviar comentários

[WinkNya](https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml&build=WinkNya%201.11.0&title=%5BWinkNya%5D%20) · [WinkNya Live](https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml&build=WinkNya%20Live%201.4.0&title=%5BWinkNya%20Live%5D%20) · [Ver relatos](https://github.com/fulingmiao/WinkNya/issues)

Clique em **Feedback** para abrir o GitHub com o produto e a versão preenchidos. **O conteúdo enviado é público.** Oculte dados privados antes de compartilhar imagens. Gravações, logs, projetos e dados do dispositivo não são anexados automaticamente.

<p align="center">
  Coautores · <a href="https://github.com/fulingmiao">fulingmiao</a> &amp; <a href="https://github.com/converyleuze673-hue">laoya</a>
</p>
