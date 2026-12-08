# Black Dahlia per ScummVM

Motore sperimentale per **Black Dahlia (1998)**, edizione Windows. Esegue gli script AGES 2.50 e legge menu, panorami, dialoghi, filmati e altri contenuti dai dati del gioco originale.

## Stato del progetto

Su Windows x64, un percorso di prova collegato tramite salvataggi intermedi ha raggiunto il finale partendo dall'apertura. Il finale è stato verificato anche con il mouse da un salvataggio ottenuto durante quel percorso, fino al ritorno al menu originale. Il motore resta sperimentale. Restano da verificare rami alternativi, varianti dei dati e la fedeltà di diverse interazioni rispetto all'eseguibile originale. [Registro dei progressi](PROGRESS.md) · [Lavoro rimanente](TODO.md)

- I panorami statici e animati supportano l'esplorazione orizzontale e verticale, i passaggi tra scene e i puntatori originali.
- La progressione AGES gestisce dialoghi, documenti interattivi, mappe, inventario, raccolta e uso degli oggetti e gli enigmi coperti dal percorso di prova.
- Il menu originale, la barra di gioco, il taccuino e le scelte di dialogo usano grafica e caratteri del gioco.
- I filmati Smacker e IAVF seguono il volume delle voci. La musica di sottofondo ha un controllo separato. Nella scheda **Gioco** delle opzioni di ScummVM, **Resa video originale** mostra le righe alternate nei filmati interlacciati.

## Avvio

Occorrono una build di ScummVM con il motore `blackdahlia` abilitato e i dati originali di Black Dahlia per Windows. Il rilevamento è stato verificato con i dati dell'edizione italiana. Mantieni la struttura dei file esistente, con `BDAHLIA`, `P1A` e le altre cartelle dei dischi nella stessa radice.

1. Apri la build di ScummVM con il motore abilitato.
2. Scegli **Aggiungi gioco** e seleziona la cartella che contiene `BDAHLIA` e `P1A`.
3. Avvia **Black Dahlia** e scegli **Nuova partita** nel menu originale.

Per controllare il rilevamento o avviare il gioco da PowerShell, usa i comandi seguenti dalla cartella dell'eseguibile. [Opzioni da riga di comando di ScummVM](https://docs.scummvm.org/en/latest/advanced_topics/command_line.html)

```powershell
.\scummvm.exe --path="C:\Giochi\Black Dahlia" --detect
.\scummvm.exe --path="C:\Giochi\Black Dahlia" blackdahlia
```

Durante l'esplorazione, trascina con il mouse o usa le frecce orizzontali per ruotare il panorama. Nei panorami della storia, **Esc** o il clic destro aprono la barra originale quando disponibile e **I** apre l'inventario. **F5** apre il menu di ScummVM. Puoi salvare e caricare da quel menu o usare **Salva** e **Ripristina** dell'interfaccia originale nelle scene in cui l'operazione è disponibile.

## Compilazione

1. Copia [`engines/blackdahlia`](engines/blackdahlia) da questo repository nella directory `engines` di un albero sorgente separato di ScummVM. [Sorgenti di ScummVM](https://github.com/scummvm/scummvm)
2. Abilita il motore con `--enable-engine=blackdahlia`. Su Windows passa l'opzione a `create_project` quando generi la soluzione per Visual Studio, poi compila in **Release x64**. Nelle build che usano `configure`, passa la stessa opzione a `./configure` e compila con `make`. [Opzioni di create_project](https://github.com/scummvm/scummvm/blob/master/devtools/create_project/create_project.cpp) · [Opzioni di configure](https://github.com/scummvm/scummvm/blob/master/configure)

## Collaudo e diagnostica

Da PowerShell, nella radice di questo repository, esegui il rilevamento, la verifica degli script AGES e le prove di apertura e salvataggio con il seguente comando.

```powershell
.\tools\test-engine.ps1 -Engine "C:\Build\scummvm.exe" -GameData "C:\Giochi\Black Dahlia" -Modes 7,9,20 -TimeoutSeconds 600
```

Usa `-DllDirectory` se la build cerca le DLL in una cartella separata. Il test deposita log e salvataggi di prova nella cartella temporanea. Le altre prove, compresi i test con il mouse e la cattura audio del mixer, sono descritte nelle [istruzioni di collaudo](AGENTS.md).

Per ispezionare risorse e passaggi, avvia ScummVM con `--boot-param=2`. Nell'anteprima, **D** apre i dettagli, **V** i filmati della scena e **N** i collegamenti locali ricavati dagli script. Il modo `--boot-param=5` verifica il catalogo dei panorami dei dischi.

## Risorse del progetto

- [Note tecniche su AGES, formati e interfaccia](docs/ages-expressions.md)
- [Strumenti di analisi e test](tools/)
- [Licenza GPL-3.0-or-later](COPYING)

Per giocare serve una copia del gioco. Le risorse originali sono lette dall'installazione dell'utente.
