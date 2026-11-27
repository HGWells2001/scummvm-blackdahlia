# Black Dahlia per ScummVM

Motore sperimentale per **Black Dahlia (1998)**, edizione Windows. Riconosce la copia esaminata, riproduce l'introduzione IAVF 2.00 con audio PCM e apre un menu ScummVM con il puntatore visibile e un fotogramma originale come sfondo. Un clic sinistro, Esc o Spazio salta l'introduzione. Nel menu, scegli **Prima scena** e usa le frecce orizzontali o trascina con il mouse per esplorare il panorama. Ai bordi, le frecce originali indicano il verso di rotazione. Tieni premuto il tasto sinistro su un bordo per ruotare in continuo. I puntatori sono letti dai file BBM dell'installazione, inclusi palette, trasparenza e punto di aggancio.

Il motore legge le tabelle di simboli e risorse AGES 2.50. Lo script di avvio fornisce il riferimento al primo script di scena, da cui viene letto il nome del panorama. L'esecuzione del bytecode AGES, i punti interattivi, i dialoghi, i puzzle e i salvataggi restano da implementare.

## Compilazione

1. Copia `engines/blackdahlia` in `engines` nei sorgenti di ScummVM.
2. Aggiungi `--enable-engine=blackdahlia` al comando `configure` o `create_project` e ricompila.
3. In ScummVM usa **Aggiungi gioco** e seleziona la cartella che contiene `BDAHLIA` e `P1A`.

Il collaudo su Windows x64 ha verificato il rilevamento e la riproduzione dei 61 fotogrammi del panorama da 2.560 × 512 pixel con dispositivi SDL simulati. Il test grafico Windows ha verificato il trascinamento, i due bordi e le frecce da tastiera. L'opzione `--boot-param=1` riproduce il panorama e termina a fine filmato. `--boot-param=2` apre direttamente la vista interattiva. `--boot-param=3` apre direttamente il menu.

## Formati

Il motore individua l'edizione tramite le impronte di `BD.AEX`, `MAINMENU.SMK` e `BDINTRO.TSH`. Il lettore IAVF ricostruisce i segmenti Smacker in memoria e usa la posizione sulla traccia PCM per temporizzare i fotogrammi. Le risorse originali si leggono dall'installazione dell'utente.

Riferimenti tecnici [MultimediaWiki IAVF](https://wiki.multimedia.cx/index.php/IAVF) e [analisi IAVF di Alex Bevilacqua](https://alexbevi.com/blog/2026/07/15/reconstructing-rippers-iavf-media-pipeline/).

Codice GPL-3.0-or-later. La copia del gioco è richiesta per l'esecuzione.
