# Black Dahlia per ScummVM

Motore sperimentale per **Black Dahlia (1998)**, edizione Windows. Riconosce la copia esaminata, riproduce l'introduzione IAVF 2.00 con audio PCM e mostra il filmato di sfondo del menu. Esc e Spazio saltano il filmato corrente.

Il supporto si ferma all'anteprima. L'interprete AGES 2.50, il menu interattivo, le scene, i dialoghi, i puzzle e i salvataggi restano da implementare.

## Compilazione

1. Copia `engines/blackdahlia` in `engines` nei sorgenti di ScummVM.
2. Aggiungi `--enable-engine=blackdahlia` al comando `configure` o `create_project` e ricompila.
3. In ScummVM usa **Aggiungi gioco** e seleziona la cartella che contiene `BDAHLIA` e `P1A`.

Il collaudo su Windows x64 ha verificato il rilevamento, la decodifica dei 2.292 fotogrammi in 16 segmenti dell'introduzione e l'arrivo al filmato del menu. Il test ha usato dispositivi SDL simulati per audio e video.

## Formati

Il motore individua l'edizione tramite le impronte di `BD.AEX`, `MAINMENU.SMK` e `BDINTRO.TSH`. Il lettore IAVF ricostruisce i segmenti Smacker in memoria e usa la posizione sulla traccia PCM per temporizzare i fotogrammi. Le risorse originali si leggono dall'installazione dell'utente.

Riferimenti tecnici [MultimediaWiki IAVF](https://wiki.multimedia.cx/index.php/IAVF) e [analisi IAVF di Alex Bevilacqua](https://alexbevi.com/blog/2026/07/15/reconstructing-rippers-iavf-media-pipeline/).

Codice GPL-3.0-or-later. La copia del gioco è richiesta per l'esecuzione.
