# Condizioni AGES 2.50

L'analisi statica riguarda `BDAHLIA/BD_WIN._XE` (x86, base PE `0x400000`, SHA-256 `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43`). Gli indirizzi dell'eseguibile sono virtuali. Quelli dei file AEX sono offset su disco.

| Evidenza | Osservazione |
| --- | --- |
| Tabella di dispatch a `0x496624`, voce `0x0d` e `0x0e` a `0x418c90` | Entrambi valutano un operando e scelgono fra due destinazioni. Nel formato su disco, l'operando inizia a +3 e comprende un byte di modalità e una parola little-endian. |
| Lettore di operandi a `0x41ab9f` | La modalità 0 legge un record tramite offset, la 1 consulta un bit numerico e la 2 risolve un nome nella lista scene. La ricerca per nome a `0x416736` consulta il bit con l'indice trovato e restituisce zero su nome sconosciuto. |
| Dispatch `0x33` a `0x41a872` e `0x34` a `0x41a93b` | Il record binario contiene due operandi con un byte fra loro. I valori 0 e 1 del byte indicano AND e OR. Il record unario nega il suo operando. Il codice originale valuta entrambi i figli dell'operatore binario. |
| Dispatch `0x35` a `0x41a97f`, `0x36` a `0x41aa1d`, `0x37` a `0x41aa8b` | Le stringhe diagnostiche a `0x48ee58`, `0x48ee64` e `0x48ee73` identificano scelte, script precedente e risposte. Questi operandi richiedono altro stato di gioco. |
| Dispatch `0x1e` a `0x41a03a` | Esegue il record chiamato per offset e ripristina il contesto della chiamata. All'avvio di `C01A` le chiamate da `0x8f4`, `0x92c` e `0x99d` puntano a tre blocchi esterni di tipo 5. |

Ghidra tramite REA ha individuato il debug delle espressioni (evidenza `ev_4489f0655a1921b185e9a6bb2656bb6894c13a1263ffce3f21a35e2e634b4e17`) e l'ordine della valutazione booleana (evidenza `ev_59566284cd57b91ac9a8cc54f6085e672cc419ecff60381871bda348a33eb665`). Gli indirizzi del dispatch e le operazioni sui record sono stati confrontati con le istruzioni PE tramite Capstone.

In `C01A.AEX`, `start/INIT` usa un NOT su un flag della lista scene a `0x8e4` e un NOT sullo script precedente a `0x963`. L'evento `N1/INIT` a `0x9e4` nega una condizione sullo stato delle scelte. La voce di dialogo a `0xa45` contiene un OR di due NOT, uno dei quali contiene un ulteriore OR. `--boot-param=7` verifica le negazioni, tutte le combinazioni della condizione annidata e il rifiuto di valutare lo stato delle scelte senza un runtime di dialogo.

I blocchi esterni a `0x0eca`, `0x0ed9` e `0x0f51` hanno a +5 un riferimento alla tabella delle risorse, rispettivamente `bdintro.tsh`, `bs101a.tsh` e `w101a.tsh`. In `P1A` sono presenti `BDINTRO.TSH` e gli alias `BS101A.SSK` e `W101A.SSK`. Il dispatch 5 a `0x41881f` invoca il lettore multimediale a `0x401abc`, elabora l'esito a `0x416d4c` e imposta a 1 il bit del nome del blocco tramite `0x41677b`. Resta da distinguere gli esiti della riproduzione e le opzioni dei blocchi esterni. Il ramo a `0x90e` rilegge il flag appena dopo la chiamata iniziale, quindi il momento dell'aggiornamento va preservato.

Per ripetere la lettura dei record sul proprio disco, eseguire `python tools/disassemble-ages.py <C01A.AEX> 0x8e4 0x9c6`. Lo strumento rispetta la tabella degli operandi del file e richiede un intervallo delimitato da record.

## Percorsi di ingresso

- Con i flag nominali vuoti, la condizione a `0x8e4` in `C01A.AEX` chiama il blocco `bdintro`. Il flag controllato a `0x90e` è `bs101a`, quindi l'esecuzione lo trova ancora spento, imposta il gruppo sottotitoli 5, chiama `bs101a` e accende i flag numerici 101 e 107. Il trasferimento a `0x94d` indica `C02A.AEX` con nome di ingresso vuoto. L'assegnazione della musica precede il secondo controllo.
- Con `bs101a` acceso, il percorso attraverso `0x95c` porta a `N1`. Arrivando da `C02A`, salta `cin101a.tsh`. Entrambe le varianti impostano il gruppo sottotitoli 3, chiamano `w101a.tsh` e passano i valori 156 e 1300 a `NEXTNODE` prima del trasferimento.
- In `C02A.AEX`, il gestore `start/INIT` verifica `cin100a2` a `0x1379`. Con il flag spento, chiama i blocchi `cin100a1` e `cin100a2` a `0x1397` e `0x139c`. Sono presenti in `P1A` come alias SSK. Seguono gli opcode `0x22` e `0x2d`, un altro gruppo di condizioni, i campioni `c02swch.wav` e `paper.wav` tramite opcode `0x24`, `NEXTNODE` e il trasferimento a `C02N1`. Il ramo condizionale a `0x1426` può invece portare al blocco `desk_note` di tipo 0.
- Nel PE, `0x22` a `0x41a162` aggiorna la palette attraverso le routine a `0x44a390` e `0x44a3f0`. `0x2d` a `0x41a67f` disegna tramite `0x459300`, usando l'intero schermo quando la larghezza o l'altezza del record è zero. `0x24` a `0x41a3c2` passa il nome del campione alla stessa routine multimediale delle chiamate esterne. La sequenza esatta di presentazione a schermo resta da confrontare con l'originale in esecuzione.
