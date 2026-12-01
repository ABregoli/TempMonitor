# TempMonitor

Monitoraggio delle temperature del computer con storico, grafico, log CSV manuale / programmato / su trigger.
C++17, interfaccia FLTK, multipiattaforma (Windows, Linux, macOS).

## Funzioni

- **Sensori**: elenco dei sensori rilevati con valore attuale, min, max e media di sessione.
  Spunta *Grafico* per tracciarli, spunta *Log* per registrarli (se nessuno è spuntato vengono registrati tutti).
- **Grafico**: finestra da 1 minuto a 24 ore, cursore con i valori sotto il mouse, soglie dei trigger tratteggiate.
- **Storico**: in memoria, durata configurabile (1–168 h); esportabile in CSV da *File → Esporta storico CSV*.
- **Log CSV**: cartella, prefisso, intervallo righe, separatore campi/decimale, decimali, nuovo file a cambio data.
  Formato predefinito `;` + `,` decimale + BOM UTF-8 → si apre direttamente con Excel in italiano.
- **Programmazione**: fasce settimanali (giorni + orario, anche a cavallo della mezzanotte) che avviano il log.
- **Trigger**: per sensore, condizione `>` soglia, `<` soglia o *salita più rapida di X °C/min*, con isteresi e
  durata minima. Azioni: avvio registrazione con **pre-trigger** (secondi presi dallo storico) e **post-trigger**,
  allarme acustico/visivo.
- **Eventi**: tutto ciò che accade (trigger, fasce, apertura/chiusura file, errori), esportabile in CSV e
  salvabile automaticamente in `<prefisso>_eventi.csv`.
- Impostazioni salvate automaticamente (Fl_Preferences: cartella utente della piattaforma).

Le tre sorgenti di registrazione (manuale, programmata, trigger) si sommano: il file resta aperto finché
almeno una è attiva; la colonna *Eventi* del CSV indica quando scattano e rientrano i trigger.

## Sorgenti dei sensori

| Piattaforma | Backend | Note |
|---|---|---|
| Windows | **LibreHardwareMonitor** / OpenHardwareMonitor via WMI | CPU per core, package, GPU, dischi, scheda madre. LHM deve essere in esecuzione (anche ridotto a icona). Premi F5 dopo averlo avviato. |
| Windows | Zone termiche ACPI (WMI) | Non richiede privilegi; su molti PC il valore è fisso o assente. Se i contatori mancano prova `MSAcpi_ThermalZoneTemperature` (richiede amministratore). |
| Windows / Linux | NVML | GPU NVIDIA, caricata dinamicamente dal driver (nessuna dipendenza di build). |
| Linux | `/sys/class/hwmon`, `/sys/class/thermal` | coretemp, k10temp, nvme, amdgpu, drivetemp… (`sudo modprobe drivetemp` per i dischi SATA). |
| macOS | SMC (IOKit) | Intel (`sp78`) e Apple Silicon (`flt`), chiavi scoperte automaticamente. |
| Tutte | Simulazione | Spunta *Sensori simulati* per provare grafico, log e trigger. |

Su Windows senza LHM di solito si vedono solo le zone ACPI e l'eventuale GPU NVIDIA: per le temperature di
CPU e dischi installa LibreHardwareMonitor (https://github.com/LibreHardwareMonitor/LibreHardwareMonitor).

## Compilazione con Visual Studio 2022 (Windows)

1. Indica dove si trova FLTK 1.4 (compilato con CMake per VS2022 x64), in uno di questi modi:
   - variabile d'ambiente `FLTK_DIR` (es. `setx FLTK_DIR "D:\lib\fltk-1.4"`, poi riavvia Visual Studio);
   - copia `FltkPaths.user.props.example` in `FltkPaths.user.props` (escluso da git) e imposta i percorsi;
   - senza nessuna delle due, viene usata la cartella `..\fltk` accanto al progetto.

   Variabili disponibili:
   - `FLTK_DIR` = sorgenti FLTK (cartella che contiene `FL\`)
   - `FLTK_BUILD_DIR` = cartella di build CMake di FLTK (contiene `FL\fl_config.h`)
   - `FLTK_LIB_DIR` = cartella con `fltk.lib` / `fltkd.lib` (predefinita `$(FLTK_BUILD_DIR)\lib\$(Configuration)`)
2. Apri `TempMonitor.sln`, scegli `Release|x64` o `Debug|x64` e compila.
3. Eseguibile in `bin\x64\<Configurazione>\TempMonitor.exe`.

Il progetto `TempMonitorSelfTest` (console, senza FLTK) elenca i sensori rilevati e prova log/trigger con i
sensori simulati: utile per verificare cosa vede il PC prima di aprire la GUI.

Se il linker non trova simboli GDI+ o comctl32 controlla le librerie aggiuntive; se il tuo fork produce librerie
con nomi diversi modifica `FLTK_LIB` in `FltkPaths.props`.

## Compilazione con CMake (Linux / macOS / Windows)

```bash
# Linux: sudo apt install libfltk1.3-dev   (oppure FLTK 1.4 compilato da sorgente)
cmake -B build -DCMAKE_BUILD_TYPE=Release            # -DFLTK_DIR=<cartella con FLTKConfig.cmake>
cmake --build build -j
./build/TempMonitorSelfTest
./build/TempMonitor
```

Su macOS: `brew install fltk`, poi gli stessi comandi.

## Struttura

```
src/core/       Monitor (thread di campionamento), History, CsvWriter, Scheduler, Trigger
src/platform/   WindowsSensors (WMI), LinuxSensors (hwmon), MacSensors (SMC), NvmlSensors, SimulatedSensors
src/gui/        MainWindow, SensorTable (Fl_Table_Row), ChartWidget
tests/          core_selftest.cpp
```

Per aggiungere un backend: implementa `ISensorProvider` (`init`, `enumerate`, `read`) e registralo in
`addPlatformProviders` o in `createAllProviders`.
