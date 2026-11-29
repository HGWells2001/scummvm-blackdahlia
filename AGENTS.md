# Motore Black Dahlia

- Lavora in `engines/blackdahlia` e compila il motore in un albero ScummVM separato. Leggi l'ultima sezione di ripresa in `PROGRESS.md` e le attività aperte in `TODO.md`.
- Usa i dati originali come input in sola lettura. Conserva nel repository codice, note tecniche e strumenti riproducibili. Escludi eseguibili del gioco, risorse, dump integrali e credenziali dai commit.
- Ricava le semantiche AGES dagli script e dall'eseguibile originale. Registra gli indirizzi, la variante analizzata, la copertura del collaudo e ciò che resta da verificare. Mantieni accessibili le viste diagnostiche mentre entra in funzione la progressione reale.
- Compila e verifica il rilevamento e i test diagnostici rilevanti prima di pubblicare un checkpoint. Aggiorna `PROGRESS.md` e `TODO.md`, crea commit descrittivi e confronta `HEAD` con `git ls-remote origin refs/heads/main` dopo il push. Evita il force push.
- Per le regressioni Windows usa `tools/test-engine.ps1` con la build separata e i dati originali. Seleziona con `-Modes` le prove rilevanti: `7` per AGES, `9` per l'apertura completa, `12` per i documenti, `13` per la prima mappa, `14` per l'arrivo e le camminate di C06A, `15` per i dialoghi di C06A. Per la prova 15 usa un timeout di almeno 300 secondi. Conserva i log fuori dal repository; non terminare una prova ancora in riproduzione solo perché non produce nuovi messaggi.
- Considera il gioco completo dopo una verifica dall'avvio originale al finale, con tutti i capitoli e gli enigmi giocabili, le condizioni di fine partita e i salvataggi verificati.
