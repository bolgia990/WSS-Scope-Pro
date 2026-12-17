# WSS ProScope – plugin VST3 per Windows

Analizzatore con forma d'onda, spettro, spettrogramma, vettorscopio stereo, correlazione,
peak / RMS / LUFS (M, S, I) / true peak. Il plugin **non modifica l'audio**: va messo su una
traccia o sul master come ultimo effetto.

## Come ottenere il file .vst3 (gratis, senza installare nulla)

1. Crea un account gratuito su https://github.com (Sign up).
2. Clicca su **New repository**, dai un nome (es. `wss-proscope`), scegli **Public**
   (le compilazioni sono illimitate; con "Private" hai comunque 2000 minuti gratis al mese) e crea.
3. Nel repository clicca **uploading an existing file** e trascina TUTTO il contenuto di questa
   cartella (comprese le cartelle `Source`, `Resources` e `.github`), poi **Commit changes**.
   - Se la cartella nascosta `.github` non viene caricata: **Add file > Create new file**,
     scrivi come nome `.github/workflows/build.yml` e incolla il contenuto del file `build.yml`.
4. Vai nella scheda **Actions**: parte da sola la compilazione "Build WSS ProScope".
   Ci vogliono circa 10-15 minuti. Se non parte, aprila e premi **Run workflow**.
5. Quando è verde, aprila e in fondo, sotto **Artifacts**, scarica `WSS-ProScope-VST3-Windows`.
6. Estrai lo zip: dentro c'è la cartella `WSS ProScope.vst3`. Copiala in
   `C:\Program Files\Common Files\VST3`
7. In Ableton Live: Impostazioni > Plug-in > attiva **VST3 System Folders** e premi **Rescan**.
   Il plugin compare tra i plug-in con il nome **WSS ProScope**.

Se la compilazione fallisce (pallino rosso), apri il job, copia le righe in rosso e mandamele.

## Uso

- **SCROLL / SCOPE**: forma d'onda che scorre oppure oscilloscopio con trigger.
- **WAVE / SPECTRUM / SPECTRO**: cosa mostra il pannello principale.
- **+ WAVE**: mostra la forma d'onda sopra lo spettro/spettrogramma.
- **L / R**: canali separati (forma d'onda e spettro).
- **FREEZE**: congela i grafici (i meter continuano).
- **TIME**: durata della finestra (1-60 s). **ZOOM**: ingrandimento verticale della forma d'onda.
  Doppio clic su una manopola per riportarla al valore iniziale.
- Passa il mouse sullo spettro per leggere frequenza e nota.
- **AUTO SCALE** (stereo): clic per attivare/disattivare. **RESET**: azzera peak max, true peak e LUFS integrato.
- Doppio clic sulla barra del titolo "WSS PROSCOPE": ingrandisce la finestra a tutto schermo / la ripristina.
  Si può anche trascinare l'angolo in basso a destra.

## Licenza

Il plugin usa il framework JUCE (licenza AGPLv3 oppure commerciale). Per uso interno allo studio
non ci sono problemi; se lo distribuite o vendete ad altri serve una licenza JUCE commerciale
oppure rilasciare il codice sorgente.
