# Ontwerp: audio en spraakbesturing

Status: ontwerp voor gefaseerde implementatie, 1 november 2026.

## Uitgangspunt

Eén controller beslist over luisteren, verwerking en voorrang. De bestaande `AudioOutput` is het uitgangspunt voor muziek, spraak en afspeelvoortgang. De bestaande filters, volumes, muziekverlichting en beheerde dependencies vormen de basis.

De firmware heeft al een verplichte audio-uitgang voor Assist, voorrang voor een aangevraagd vervolggesprek en een getypeerde lokale afspeelopdracht met afzonderlijke afhandeling van annulering. De gebruiker bevestigde dat startpiep, antwoord, aankondiging en annulering werken; een uitgebreide fysieke acceptatie ontbreekt. De uitgebreidere controller en de onderstaande verbeteringen zijn nog ontwerp.

Hardware en formaten blijven ESP32-S3 N16R8, ESP-IDF 6.0.1, PCM5102A op BCLK 6 / LRCK 5 / DOUT 7 en INMP441 op WS 8 / SCK 18 / SD 17. De DAC werkt op 48 kHz stereo, 16-bit; Assist ontvangt 16 kHz mono, 16-bit PCM.

```mermaid
flowchart LR
    Mic[Microfoon] --> DSP["AEC, filters, gain"] --> HA["HA: wake en STT"]
    HA --> Controller[Spraakcontroller] --> HA
    Muziek[Sendspin] --> Mixer[AudioOutput]
    TTS[Spraak en pieptonen] --> Mixer --> DAC[DAC]
    DAC --> Ref[AEC-referentie] --> DSP
    Mixer --> Controller
```

## Spraakcontroller

De controller draait in de bestaande Assist-taak en beheert de microfoonroute, muziekdemping, afspeelopdrachten en zichtbare status. Per transactie en verbinding gebruikt hij een ID; late berichten mogen een nieuwe transactie niet wijzigen. Audio blijft in begrensde buffers, buiten de besturingsqueue.

| Toestand | Gedrag | HA-status |
| --- | --- | --- |
| Wachten op verbinding of voice ownership | Geen Assist-opname; muziek normaal | `offline` of `idle` |
| Wake bewaken | Wake-audio verzenden; muziek normaal | `idle` |
| Opname voorbereiden | Startpiep en STT voorbereiden; muziek gedempt | `starting` |
| Luisteren | Geldige samples naar STT; muziek gedempt | `listening` |
| Verwerken | Transcript controleren en opdracht verwerken; muziek normaal | `processing` |
| Spreken | Antwoord of aankondiging afspelen; muziek zachter | `speaking` |
| Herstellen | Oude verbinding en opname beëindigen; muziek normaal | `error` of `offline` |

De bestaande Assist-taak houdt één getypeerde lokale afspeelopdracht bij: startpiep, eindpiep, antwoord, aankondiging of opstartspraak. Start, deadline en afhandeling van het resultaat delen één pad; de piepgate en wachtende opdrachten behouden hun eigen timing en voorrang. Een eindpiep mag tijdens verwerking spelen. De beoogde controller handelt verlies en annulering eerst af, daarna een lopend gesprek of vervolg, vervolgens een wachtende aankondiging en ten slotte wakebewaking. De bestaande limiet van één wachtende aankondiging en 85 seconden blijft gelden.

De huidige opstartspraak vraagt eenmaal na de eerste succesvolle HA-verbinding “Johan is gestart.” aan bij de ingestelde Assist-pipeline. Opstartspraak en lokale aankondigingen delen dezelfde controle of de spraakuitgang beschikbaar is; opstartspraak vereist daarnaast een HA-verbinding en geeft voorrang aan een wachtende aankondiging. Het voorbeeld gebruikt dezelfde lokale spraakuitgang en gain als directe antwoorden en vervalt bij een fout of als het te lang op afspelen wacht. HA en de TTS-dienst moeten beschikbaar zijn. De verwijderde Bose-meetfunctie en meettonen maken geen deel uit van dit ontwerp.

## Opname en opdracht

Iedere commandostart via wakewoord, remote start of vervolg heeft één startpiep. Na de werkelijk afgespeelde piep en een gemeten uitklinktijd kan de gebruiker spreken. De startpiep is niet instelbaar. Spraak tijdens de piep of direct achter het wakewoord is niet gegarandeerd herkenbaar.

De huidige verse STT-run blijft behouden vanwege een eerder waargenomen vroeg einde van de opname. De wake-run eindigt bij STT en wordt na detectie ingetrokken; een verse STT-run begint zonder dat de oude run een opdracht kan uitvoeren. De vaste wake-tail van 600 ms vervalt. De bestaande 80 ms uitklinktijd is een startwaarde voor fysieke kalibratie, geen bewezen waarde.

Vanaf de geldige samplegrens worden microfoonsamples bewaard, ook als HA nog opstart. Pas als de STT-handler en die grens gereed zijn, verschijnt `listening` en worden de bewaarde samples eenmaal en in volgorde verzonden. Houd rekening met AEC-lookahead en, indien ingeschakeld, de 512 samples vertraging van de denoiser. Een ringbuffer van aanvankelijk 2 seconden vraagt 64 KB PSRAM; bij overschrijving of een gat faalt de opname zichtbaar.

RX-blokken krijgen een volgnummer en samplepositie. Ontbrekende microfoon- of transportblokken maken het hele commando ongeldig; de taak annuleert het en herstelt de filterhistorie. Ook met AEC uit moet verlies worden gedetecteerd. Een ontbrekende AEC-referentie is een kwaliteitsprobleem: bypass AEC met een expliciete status, zonder gezonde microfoonsamples als verloren te markeren.

STT eindigt vóór de intent. Lege tekst, bekende STT-artefacten en exacte stopfrasen worden lokaal afgevangen; alleen een geldig transcript start de intent-run. Een annulering kan latere verwerking stoppen, maar een al uitgevoerde HA-actie niet terugdraaien. Stilte start geen automatische nieuwe commandopoging.

## Audio-uitgang en synchronisatie

Behoud eerst `AudioOutput`: die mengt al Sendspin en spraak en kan spraak rechtstreeks schrijven als muziek niet tijdig wordt aangeleverd. De huidige hardwarequeue is zes blokken van 240 stereoframes (30 ms); het bestaande TTS-buffer vangt netwerkvariatie op. Sendspin krijgt alleen het werkelijk overgenomen, frame-uitgelijnde prefix terug, binnen de toegestane schrijftijd. Test gedeeltelijke writes, startup, onderloop en annulering met en zonder muziek voordat een andere uitgang nodig wordt geacht.

De AEC-referentie komt van de werkelijk uitgegeven DAC-data. Het gewenste contract is dat een lokale aankondiging pas `done` krijgt nadat de laatste frame via DMA is voltooid; de huidige drain wacht ongeveer de geschatte hardwarequeueduur en bewijst die voltooiing niet. Een door HA geaccepteerde Music Assistant-fallback is alleen `HandedOff`: daadwerkelijke voltooiing is daarmee niet bewezen. Na gedeeltelijke spraak volgt geen automatische fallback.

De DMA-callback telt momenteel alle voltooide uitgangsframes; tijdens een actieve stream meldt de hoofdtaak die aan Sendspin. De library vergelijkt die voortgang met haar gebufferde frames en gebruikt de voltooitijd voor synchronisatie. Bij startup en onderloop kan hardwarestilte daarin meetellen; eerder zijn underflows waargenomen. Alleen bronframes tellen is niet bewezen veilig: een eerdere poging voorkwam muziekstart. Onderzoek daarom eerst met de huidige uitgang en de echte gepinde library hoe bronframes, hardwarestilte en tijdgaten correct verwerkt worden, inclusief resynchronisatie. Geen wijziging aan de timing zonder integratieproef en fysieke meting.

Alleen als de bestaande uitgang na die proef de vereiste timing of voltooiing niet betrouwbaar kan bieden, volgt een prototype voor een afzonderlijke renderer en bronadministratie. Als de Sendspin-API queuegaten niet kan representeren, is ondersteunde resynchronisatie of een beheerde, gepinde upstreamwijziging nodig. ISR-werk blijft begrensd: geen DSP, allocatie, logging, netwerkwerk, NVS of Sendspin-aanroepen.

Behoud de huidige gain en mute: het uiteindelijke DAC-signaal wordt gehalveerd en begrensd; Sendspin-muziek krijgt daarnaast een extra verzwakking tot een achtste van zijn amplitude bij het ingestelde playervolume. Muziek wordt tijdens capture gedempt en tijdens lokale spraak nog eens gehalveerd. Directe spraak en pieptonen behouden hun bestaande gain. Annulering stopt nieuwe productie; reeds ingeplande frames kunnen tot de queuegrens naklinken.

## AEC en resources

De huidige mono-AEC kan willekeurige stereo met verschillende akoestische paden niet volledig beschrijven. Stereo met mono-AEC blijft daarom experimenteel. Een optioneel monouitgangsprofiel kan een passend enkelvoudig referentiesignaal leveren, met verlies van stereobreedte. Echte stereo-AEC vereist een geschikte beheerde implementatie en afzonderlijke CPU-, RAM- en akoestische proeven.

De bestaande microfoon-, Assist- en TTS-taken blijven; de voorgestelde capturebuffer vraagt aanvankelijk 64 KB PSRAM. Een eventuele renderer vraagt daarnaast eigen buffers, stack en metadata. Hergebruik bestaande buffers waar mogelijk. De eerdere observatie van ongeveer 19 KB vrij intern RAM met AEC maakt meting van minimumheap, grootste vrije blok, stackmarges en CPU-belasting onder TLS, TTS en diagnostiek noodzakelijk. ISR-data blijft in intern RAM.

Start de audioresources en controller voordat netwerkverzoeken jobs kunnen starten. Kritieke fouten en annuleringen mogen bij een volle eventqueue niet verloren gaan. Telemetrie en HomeDash zijn begrensde nevenactiviteiten.

## Uitvoering en acceptatie

1. **Controller en prioriteiten:** voer één toestand en expliciete job-/transactie-ID's in. Test oude events, annulering, een vervolg met wachtende aankondiging en foutafhandeling.
2. **Capture en STT:** voer samplegrenzen, verliesdetectie en STT-vóór-intent in. Test één startpiep per commandostart, bewaarde aanloop, gaten, stopfrasen en artefacten. Controleer wake/VAD en de uitklinktijd fysiek.
3. **Bestaande audio-uitgang:** toets gedeeltelijke writes, muziekonderloop, annulering, daadwerkelijke voltooiing en de Sendspin-tijdrekening met de echte library. Meet timing, CPU en intern RAM.
4. **Alleen indien nodig:** prototypeer een renderer en bronadministratie; vervang de huidige uitgang pas na de integratie- en hardwareproef.
5. **AEC-profiel:** vergelijk stereo en optioneel mono met onafhankelijke kanalen, tegenfase en ongelijke akoestische paden. Meet herkenning op het apparaat.

Elke firmwarestap krijgt betekenisvolle hosttests, een vermelding in `CHANGES.md` en een build via `./scripts/idf.sh build`. Wijzig `managed_components` niet; dependencies blijven beheerd en gepind. Een build bewijst geen fysieke werking.

Voor fysieke acceptatie: minimaal 20 wake-/commandopogingen per afgesproken combinatie van muziek uit/aan, eindpiep uit/aan en normaal/verhoogd speakerniveau. Leg eerste-pogingsucces, ontbrekende beginwoorden, valse starts en latency vast. Observeer daarnaast minimaal 30 minuten stilte/muziek en vergelijk muziektiming met een tweede Sendspin-speler of meetreferentie.

Contracten: [Home Assistant Assist-pipelines](https://contributors.home-assistant.io/core/internals/assist-pipelines/) en [ESP-IDF 6.0.1 I2S](https://docs.espressif.com/projects/esp-idf/en/v6.0.1/esp32s3/api-reference/peripherals/i2s.html). Test de werkelijk geïnstalleerde HA-versie en de timing op hardware.
