<!-- workline
sources: []
-->

# Changelog

All notable changes to DomoticsCore will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project follows [Semantic Versioning](https://semver.org/spec/v2.0.0.html)
— with one departure, recorded here rather than left to be discovered.

> **2.1.0 removed eight public symbols and shipped as a minor release.** Under
> strict SemVer that is a major change, and `2.x` consumers who expected a minor
> update to be safe did not get one.
>
> The decision was taken knowingly. Seven of the eight — the six `OTAConfig`
> security fields and `SystemConfig::otaPassword` — were read by no code path,
> so removing them takes away nothing a caller could have depended on; the break
> is at compile time and it is loud.
>
> The eighth is different and is the reason this note exists.
> `OTAEvents::EVENT_COMPLETE` **did** fire. Code referencing the constant fails
> to compile, but code subscribing by string literal — `on("ota/complete", ...)`
> — still compiles, still runs, and silently never fires again. That is the one
> removal a reader could miss entirely, and no version number would have warned
> them either way.
>
> Releases that remove public API will say so at the top of their entry, as
> 2.1.0 does. If you need the guarantee that a minor release never breaks you,
> pin an exact version.

## [2.15.1](https://github.com/JN0V/DomoticsCore/compare/v2.15.0...v2.15.1) (2027-01-02)


### Bug Fixes

* see a lost address as a wifi loss ([#631](https://github.com/JN0V/DomoticsCore/issues/631)) ([71674d8](https://github.com/JN0V/DomoticsCore/commit/71674d835793ea572f8893e50910a8e54af064d3))
* space the searches beside the rescue ap 150 s apart ([#613](https://github.com/JN0V/DomoticsCore/issues/613)) ([8eb1bd1](https://github.com/JN0V/DomoticsCore/commit/8eb1bd1ac8e6a8eb61c4bac642445cd53679977f))

## [2.15.0](https://github.com/JN0V/DomoticsCore/compare/v2.14.1...v2.15.0) (2027-01-02)


### Features

* announce published attributes in the discovery ([#426](https://github.com/JN0V/DomoticsCore/issues/426)) ([a8f56c0](https://github.com/JN0V/DomoticsCore/commit/a8f56c02040b899bcddf1346d83ad450285d0abf))
* open a rescue access point when wifi stays lost ([#429](https://github.com/JN0V/DomoticsCore/issues/429)) ([7e44747](https://github.com/JN0V/DomoticsCore/commit/7e44747cfc4184a4b0788a72aa2ef9e1b0e5d48e))
* show when the device stops answering ([#567](https://github.com/JN0V/DomoticsCore/issues/567)) ([797b35c](https://github.com/JN0V/DomoticsCore/commit/797b35cd194e3cfd5fdb5ec12af46d0c343374f5))
* start components added after begin on next loop ([#478](https://github.com/JN0V/DomoticsCore/issues/478)) ([84e19c0](https://github.com/JN0V/DomoticsCore/commit/84e19c0c7effbb169938c84cce3ffe7432559f71))
* the Arduino IDE cannot build the library, the root has no ([#304](https://github.com/JN0V/DomoticsCore/issues/304)) ([b28c7f6](https://github.com/JN0V/DomoticsCore/commit/b28c7f6d5b558d10cdaa8047d46a31ed0dfc4ca9))


### Bug Fixes

* add a board test of the EventBus model vs heap ([#365](https://github.com/JN0V/DomoticsCore/issues/365)) ([6c10585](https://github.com/JN0V/DomoticsCore/commit/6c105859f1bb6f379f98910a58d7cc50247ef2a5))
* apply a wifi name or password saved from the page ([#453](https://github.com/JN0V/DomoticsCore/issues/453)) ([3555051](https://github.com/JN0V/DomoticsCore/commit/3555051d77df4cbb2f9c47058417af85c0f556c1))
* arm the loop watchdog on arduino cores 3 and 4 ([#514](https://github.com/JN0V/DomoticsCore/issues/514)) ([6849375](https://github.com/JN0V/DomoticsCore/commit/6849375f721349c09b25a945862a042d673b3a25))
* ask Core 1.15.0 where its renamed names are used ([#557](https://github.com/JN0V/DomoticsCore/issues/557)) ([e026708](https://github.com/JN0V/DomoticsCore/commit/e0267080d23ba63fd401936188c8f42dfdb30bbb))
* avoid two mqtt attempts in one loop turn ([#583](https://github.com/JN0V/DomoticsCore/issues/583)) ([830673b](https://github.com/JN0V/DomoticsCore/commit/830673b7698f2714d87ee8a50ea8335188847728))
* bound mqtt tls connect within the loop watchdog ([#518](https://github.com/JN0V/DomoticsCore/issues/518)) ([f256d2c](https://github.com/JN0V/DomoticsCore/commit/f256d2cf2649bbb232dd4923d6ced2ab9a41cae7))
* build on espressif32 7.1.3, 8.0.0 and 9.0.0 ([#521](https://github.com/JN0V/DomoticsCore/issues/521)) ([8144453](https://github.com/JN0V/DomoticsCore/commit/81444538a0f50a8b7786d11755c72dd1bee0a356))
* CHANGELOG references nonexistent docs/migration/ ([#309](https://github.com/JN0V/DomoticsCore/issues/309)) ([91e7d88](https://github.com/JN0V/DomoticsCore/commit/91e7d88f96b2f7aa098a8e77fe6f06a076886bdf))
* cleaned default will topic for # and + in client id ([#607](https://github.com/JN0V/DomoticsCore/issues/607)) ([acd80dd](https://github.com/JN0V/DomoticsCore/commit/acd80dd09635a4a6944b01711971c9366c4f163a))
* clear a refusal message at the person's own edit ([#469](https://github.com/JN0V/DomoticsCore/issues/469)) ([c65cb16](https://github.com/JN0V/DomoticsCore/commit/c65cb16d366eeeb324fa60fb709b8127f44b3499))
* clear renamed entities ([#413](https://github.com/JN0V/DomoticsCore/issues/413)) ([237047f](https://github.com/JN0V/DomoticsCore/commit/237047fa5d62c8449bf9aa2bca330c03c68c8bdc))
* clear the DNS cache under lwIP's lock before MQTT ([#580](https://github.com/JN0V/DomoticsCore/issues/580)) ([bfa65b3](https://github.com/JN0V/DomoticsCore/commit/bfa65b3074c4bca474c21a867df766edb33c05ba))
* close each event page on its own when the ap stops ([#604](https://github.com/JN0V/DomoticsCore/issues/604)) ([476b00e](https://github.com/JN0V/DomoticsCore/commit/476b00ef62569d66a2177a48ef546d2f574e8122))
* **core:** changes public API: `IComponent`'s protected members `__dc_eventBus`, `__dc_core`, `__dc_registry` and their setters lose their two leading underscores (`dc_eventBus`, `dc_core`, `dc_registry`, `dc_setEventBus`, `dc_setCore`, `dc_setRegistry`); in a subclass that uses them, replace `__dc_` with `dc_` ([ab69216](https://github.com/JN0V/DomoticsCore/commit/ab692169bb46cc25bdf3bd531b6405a7e1fe5399))
* correct seven claims in three docs pages ([#371](https://github.com/JN0V/DomoticsCore/issues/371)) ([6eb20c7](https://github.com/JN0V/DomoticsCore/commit/6eb20c744b0aa88277560f58aa8177a8c7bc5483))
* correct the remaining docs claims fixed ([#491](https://github.com/JN0V/DomoticsCore/issues/491)) ([b187741](https://github.com/JN0V/DomoticsCore/commit/b187741baedab72162aafc5399754484e778f9ff))
* count the wraps of millis in one uptime for all ([#553](https://github.com/JN0V/DomoticsCore/issues/553)) ([9b6d172](https://github.com/JN0V/DomoticsCore/commit/9b6d17252cb569f1d0a1b8724bd63565c9613df0))
* **domoticscore-led:** keep a led at brightness 0 dark ([#419](https://github.com/JN0V/DomoticsCore/issues/419)) ([50168df](https://github.com/JN0V/DomoticsCore/commit/50168dfb47a0e41787199b161d6c7922a87a65f1))
* **domoticscore-led:** keep the led page and led in sync ([#402](https://github.com/JN0V/DomoticsCore/issues/402)) ([03bd914](https://github.com/JN0V/DomoticsCore/commit/03bd91454ed917d6808f0425c404fa556c7764d0))
* **domoticscore-mqtt:** keep mqtt off once switched off ([#400](https://github.com/JN0V/DomoticsCore/issues/400)) ([553c59e](https://github.com/JN0V/DomoticsCore/commit/553c59e1bfc028a66220dfd36a941f4a4266d8e4))
* **domoticscore-mqtt:** switch mqtt off after a drop too ([#425](https://github.com/JN0V/DomoticsCore/issues/425)) ([b9af251](https://github.com/JN0V/DomoticsCore/commit/b9af25103f2b04d0c96cad95d0df5cca19637973))
* **domoticscore-ntp:** fix the jerusalem preset rule ([#401](https://github.com/JN0V/DomoticsCore/issues/401)) ([2777a55](https://github.com/JN0V/DomoticsCore/commit/2777a55f82392723c4891e14cc1dc1bfe757229a))
* **domoticscore-ota:** a failed check keeps the restart ([#488](https://github.com/JN0V/DomoticsCore/issues/488)) ([f3a6998](https://github.com/JN0V/DomoticsCore/commit/f3a6998fa3f29ec3a5f52592565703a686e53e0d))
* **domoticscore-ota:** keep the restart ask past checks ([#428](https://github.com/JN0V/DomoticsCore/issues/428)) ([3939048](https://github.com/JN0V/DomoticsCore/commit/3939048e987f1c8b430c79784677113642b6bfae))
* **domoticscore-ota:** reschedule the no-address check ([#403](https://github.com/JN0V/DomoticsCore/issues/403)) ([1b0cf41](https://github.com/JN0V/DomoticsCore/commit/1b0cf41ef86a0b21cc8652049209a6e945d7d464))
* **domoticscore-ota:** restart waits past a second ask ([#431](https://github.com/JN0V/DomoticsCore/issues/431)) ([12dd279](https://github.com/JN0V/DomoticsCore/commit/12dd279be5eadeba4bf0a9df49fc943f1c09aedd))
* **domoticscore-ota:** the code of [#390](https://github.com/JN0V/DomoticsCore/issues/390) ([#415](https://github.com/JN0V/DomoticsCore/issues/415)) ([8a71795](https://github.com/JN0V/DomoticsCore/commit/8a7179554ada26c2b15e49592c61b1c2d38aa8b3))
* **domoticscore-storage:** keep stored texts out of logs ([#452](https://github.com/JN0V/DomoticsCore/issues/452)) ([81d6b44](https://github.com/JN0V/DomoticsCore/commit/81d6b44ec3e79fdaafc782c67a113ef80a0007eb))
* **domoticscore-webui:** keep refusals through edit ([#476](https://github.com/JN0V/DomoticsCore/issues/476)) ([8926ac8](https://github.com/JN0V/DomoticsCore/commit/8926ac8483be90c5c14a03140b1eef3cb31465de))
* **domoticscore-webui:** let long component names wrap ([#581](https://github.com/JN0V/DomoticsCore/issues/581)) ([984a10c](https://github.com/JN0V/DomoticsCore/commit/984a10c7fdbc60a5f6cd617f283041b1ea300163))
* **domoticscore-webui:** skip webui embed before lookup ([#380](https://github.com/JN0V/DomoticsCore/issues/380)) ([4f7fba1](https://github.com/JN0V/DomoticsCore/commit/4f7fba1d57d629527b5b9441165ab161311c1226))
* **domoticscore-wifi:** keep rescue AP heard in searches ([#574](https://github.com/JN0V/DomoticsCore/issues/574)) ([d102953](https://github.com/JN0V/DomoticsCore/commit/d102953321042260c685672f6cd00447436de775))
* **domoticscore-wifi:** keep the password on ap off ([#418](https://github.com/JN0V/DomoticsCore/issues/418)) ([cd73bd2](https://github.com/JN0V/DomoticsCore/commit/cd73bd2bc16d1e07758a55574886b7db60bf4e84))
* **domoticscore-wifi:** keep the saved wifi password ([#404](https://github.com/JN0V/DomoticsCore/issues/404)) ([da8c26e](https://github.com/JN0V/DomoticsCore/commit/da8c26e6caab5cf5df9eaeb3b796789ed2214efe))
* **domoticscore-wifi:** set no-sleep before each connect ([#383](https://github.com/JN0V/DomoticsCore/issues/383)) ([edd855b](https://github.com/JN0V/DomoticsCore/commit/edd855bdea60dae3ebf82d2d84aba7702312c8f3))
* **domoticscore:** answer a wifi save before leaving ([#481](https://github.com/JN0V/DomoticsCore/issues/481)) ([9f0eb77](https://github.com/JN0V/DomoticsCore/commit/9f0eb778d6bb27711a8487e441be95a73a01832d))
* **domoticscore:** switch wifi status on named constants ([#366](https://github.com/JN0V/DomoticsCore/issues/366)) ([cce3adc](https://github.com/JN0V/DomoticsCore/commit/cce3adc936aa5de03c879ec8ec94c93ea80e446a))
* drop a console client whose line fails to go out ([#571](https://github.com/JN0V/DomoticsCore/issues/571)) ([97b294b](https://github.com/JN0V/DomoticsCore/commit/97b294b976a0d90c2c3b090bbed4117d87259b1c))
* drop a console client whose log line fails to send ([#560](https://github.com/JN0V/DomoticsCore/issues/560)) ([6f53e0a](https://github.com/JN0V/DomoticsCore/commit/6f53e0a51a764e102519d3142dc2e1bbd082ad3c))
* drop the arduino workflow the reference names ([#384](https://github.com/JN0V/DomoticsCore/issues/384)) ([ad30f2d](https://github.com/JN0V/DomoticsCore/commit/ad30f2d91815e4d76bfb8ea156f54fb260bae826))
* drop the mqtt queue and queue nothing while off ([#463](https://github.com/JN0V/DomoticsCore/issues/463)) ([1f29ecb](https://github.com/JN0V/DomoticsCore/commit/1f29ecba87b4715abc0bed4984da9f4eee334aaf))
* end a search when a client joins the rescue ap ([#592](https://github.com/JN0V/DomoticsCore/issues/592)) ([5ceb833](https://github.com/JN0V/DomoticsCore/commit/5ceb833c1850bf374ebc2078e977b13f6bed8ef0))
* feed the loop watchdog while download bytes arrive ([#519](https://github.com/JN0V/DomoticsCore/issues/519)) ([77fb53d](https://github.com/JN0V/DomoticsCore/commit/77fb53d24bc8b6715df5e695dd16fe21af3b0c84))
* install the update address firmware once per change ([#470](https://github.com/JN0V/DomoticsCore/issues/470)) ([cf0ccef](https://github.com/JN0V/DomoticsCore/commit/cf0ccef7220b3b8b8b31b5d5f5eb57f30f29ab56))
* keep a joined page network over the firmware one ([#460](https://github.com/JN0V/DomoticsCore/issues/460)) ([2b59385](https://github.com/JN0V/DomoticsCore/commit/2b593857bff24e16cb8a32d12c671386a0b2583d))
* keep a led as it is when the led page shows it ([#441](https://github.com/JN0V/DomoticsCore/issues/441)) ([48a7d85](https://github.com/JN0V/DomoticsCore/commit/48a7d857e796b900538710dbcfaca4b4a3cec08d))
* keep mqtt off across a wifi cut and a reboot ([#457](https://github.com/JN0V/DomoticsCore/issues/457)) ([886a706](https://github.com/JN0V/DomoticsCore/commit/886a7065ea96f9c9c53ddbf3d7902397a8ade703))
* keep the esp8266 ota record on an erased file area ([#475](https://github.com/JN0V/DomoticsCore/issues/475)) ([d7daf58](https://github.com/JN0V/DomoticsCore/commit/d7daf58e6f5a526acf4b920a31d78d111895d43c))
* keep the firmware's AP password over an empty one ([#584](https://github.com/JN0V/DomoticsCore/issues/584)) ([d2cb07e](https://github.com/JN0V/DomoticsCore/commit/d2cb07e8bf46f83da0db7df8906a6db4ac1dc50d))
* keep the OTA check interval across the millis wrap ([#499](https://github.com/JN0V/DomoticsCore/issues/499)) ([c6818c1](https://github.com/JN0V/DomoticsCore/commit/c6818c15305117c0a32eccc4708c47c0c4de71d2))
* let the oldest offline mqtt messages give way ([#467](https://github.com/JN0V/DomoticsCore/issues/467)) ([195f5a7](https://github.com/JN0V/DomoticsCore/commit/195f5a7faf26abb76db5379b61b9e590a003470a))
* let the webui cards and header fit a phone screen ([#528](https://github.com/JN0V/DomoticsCore/issues/528)) ([ae106bb](https://github.com/JN0V/DomoticsCore/commit/ae106bbe18b0dd7e0d9c06894e9508a866f518f4))
* make manifest checks compare the firmware version ([#534](https://github.com/JN0V/DomoticsCore/issues/534)) ([d1688f1](https://github.com/JN0V/DomoticsCore/commit/d1688f169aa08520825d08692eb3ae9b96089070))
* move ESP32 builds to espressif32 8.0.0 ([#529](https://github.com/JN0V/DomoticsCore/issues/529)) ([f6f2b95](https://github.com/JN0V/DomoticsCore/commit/f6f2b953fa32ccf8b2b9313ce3673a958644c708))
* MQTT WebUI: editing the Last Will topic leaves ([#312](https://github.com/JN0V/DomoticsCore/issues/312)) ([1fb33aa](https://github.com/JN0V/DomoticsCore/commit/1fb33aad6fa5daf4a5357e60937db5ef287ae4ed))
* name a broken library.json in the version check ([#466](https://github.com/JN0V/DomoticsCore/issues/466)) ([e50beb1](https://github.com/JN0V/DomoticsCore/commit/e50beb17fa9f1f2027a16d10d11de5f3c479998d))
* pace sends to the queue ([#451](https://github.com/JN0V/DomoticsCore/issues/451)) ([df6be43](https://github.com/JN0V/DomoticsCore/commit/df6be4355e019a6419af91def697954f6107b36d))
* print the WebUIOnly address the device answers on ([#561](https://github.com/JN0V/DomoticsCore/issues/561)) ([8a7fe02](https://github.com/JN0V/DomoticsCore/commit/8a7fe02455d934819e00d8426bdb9f2d8f2f2700))
* record a published switch or light state on it ([#539](https://github.com/JN0V/DomoticsCore/issues/539)) ([046d119](https://github.com/JN0V/DomoticsCore/commit/046d119f5c752e078213dc1f6de53eb11b0dc4ed))
* refuse a webui password or username too long ([#498](https://github.com/JN0V/DomoticsCore/issues/498)) ([b8a2cf0](https://github.com/JN0V/DomoticsCore/commit/b8a2cf0d2747eaf5ea66fbc0e50ed8b6aaadbd3b))
* replace refused characters in the node id with _ ([#537](https://github.com/JN0V/DomoticsCore/issues/537)) ([ad15778](https://github.com/JN0V/DomoticsCore/commit/ad157780eeb27c8dc445c8843808c22387b1c7ad))
* require ESPAsyncWebServer 3.11.2 or later ([#513](https://github.com/JN0V/DomoticsCore/issues/513)) ([a972833](https://github.com/JN0V/DomoticsCore/commit/a972833444ddf7e4ed998686b5dc0bc412d9af6e))
* say where the debug level goes in the tips ([#597](https://github.com/JN0V/DomoticsCore/issues/597)) ([bb5cda1](https://github.com/JN0V/DomoticsCore/commit/bb5cda14a212b4164f84294efb5553d96d2a9e8c))
* send a switch's own payloads for publishState bool ([#546](https://github.com/JN0V/DomoticsCore/issues/546)) ([b85e58a](https://github.com/JN0V/DomoticsCore/commit/b85e58af6c84ed409a37164db35e638a6293ab84))
* send offline before mqtt is switched off ([#461](https://github.com/JN0V/DomoticsCore/issues/461)) ([9536b33](https://github.com/JN0V/DomoticsCore/commit/9536b3320bc7c3533e6b526d067538cb5595910b))
* send sse events one at a time, once acknowledged ([#590](https://github.com/JN0V/DomoticsCore/issues/590)) ([821d47e](https://github.com/JN0V/DomoticsCore/commit/821d47e8ce943f7ee1029a1766cbff28476a0e51))
* send the wifi card's save in one request ([#473](https://github.com/JN0V/DomoticsCore/issues/473)) ([9188b58](https://github.com/JN0V/DomoticsCore/commit/9188b58c9fac724e7612ad6976a688fe240a2d69))
* skip a check while an install waits its restart ([#442](https://github.com/JN0V/DomoticsCore/issues/442)) ([cef8d1f](https://github.com/JN0V/DomoticsCore/commit/cef8d1f820406749108af6762bbc7250f4d2188f))
* skip generated HA topic as named on settings load ([#379](https://github.com/JN0V/DomoticsCore/issues/379)) ([26181f7](https://github.com/JN0V/DomoticsCore/commit/26181f7601c046be40a28d798ac586cf77a0bd6c))
* space the searches beside the open rescue AP ([#559](https://github.com/JN0V/DomoticsCore/issues/559)) ([9e917f6](https://github.com/JN0V/DomoticsCore/commit/9e917f65333cb505c703b8af7e43dc07a7e7309a))
* teach the mqtt events in place of removed callbacks ([#414](https://github.com/JN0V/DomoticsCore/issues/414)) ([0925c89](https://github.com/JN0V/DomoticsCore/commit/0925c89ca355b03d2f6e07713caab74bbfe7a6f1))
* the code of [#544](https://github.com/JN0V/DomoticsCore/issues/544) ([#588](https://github.com/JN0V/DomoticsCore/issues/588)) ([89e3f7e](https://github.com/JN0V/DomoticsCore/commit/89e3f7ebaddfca06b911bd532f3396bde3e6825f))
* try a saved network however long the device has run ([#487](https://github.com/JN0V/DomoticsCore/issues/487)) ([0b0851a](https://github.com/JN0V/DomoticsCore/commit/0b0851a124bea2d437c8f617b96c028da02bb019))
* write a light's topics from home assistant's "~" ([#533](https://github.com/JN0V/DomoticsCore/issues/533)) ([5e76e3b](https://github.com/JN0V/DomoticsCore/commit/5e76e3bb5d26dc52a3fc216195048837b82f0db2))

## [Unreleased]

> **ESPAsyncWebServer 3.11.2 is now the minimum.** Two advisories were published
> on ESPAsyncWebServer in June 2026, both rated high:
>
> - **CVE-2026-54571**, fixed in 3.11.1.
> - **CVE-2026-62966** (CVSS 7.5, no login needed), fixed in 3.11.2: a crafted
>   request to an upload or OTA route reboots the device.
>
> `library.json` asked for `^3.8.0` (`>=3.8.0` in `DomoticsCore-WebUI`), so a
> project that already held 3.8.0 kept it. Every manifest, example
> `platformio.ini` and `platformio.ini.template` now asks for
> `ESP32Async/ESPAsyncWebServer@^3.11.2` (`>=3.11.2` in `library.properties`
> and `DomoticsCore-WebUI/library.json`).
>
> PlatformIO lets a project's own `lib_deps` pin win: it installs the version
> DomoticsCore asks beside the pinned one, then builds the pinned one and reports
> no conflict. So a build that includes `DomoticsCore/WebUI.h` against a version
> older than 3.11.2 now stops with
> `#error "DomoticsCore needs ESPAsyncWebServer 3.11.2 or later ..."`
> (`DomoticsCore/WebUI/AsyncWebServerMinimum.h`). Raise the project's pin to
> `ESP32Async/ESPAsyncWebServer@^3.11.2`, or remove it. If a project already
> holds an older copy in `.pio/libdeps`, run `pio pkg update` once or delete
> its `.pio`.

> **ESP32 builds move to `espressif32@8.0.0`** (Arduino core 3, ESP-IDF 5).
> The 7.1.3 line (Arduino core 2.0.17, ESP-IDF 4.4) has had no security fixes
> since July 2024. Every example, unit project, on-device suite and
> `platformio.ini.template` now pins `platform = espressif32@8.0.0`; do the
> same in your project.
>
> 8.0.0's build script adds `-DCORE_DEBUG_LEVEL=0` after the project's own
> level, which compiles every log line out. Each ESP32 environment now removes
> it; add it to your own `build_unflags`, in each ESP32 environment (a line in
> `[env]` only is lost where an environment sets its own), and set your own
> level in `build_flags` (`3` keeps information and warnings; `2` warnings and
> errors, `1` errors only):
>
> ```ini
> build_flags = -DCORE_DEBUG_LEVEL=3
> build_unflags = -std=gnu++11 -DCORE_DEBUG_LEVEL=0
> ```
>
> Images grow: FullStack's `firmware.bin` goes from 1,443,040 to 1,579,792
> bytes on `esp32dev` and from 1,515,120 to 1,718,672 on `esp32c3`, in a slot
> of 1,966,080 (`min_spiffs.csv`, OTA kept). If you installed the 8.0.0
> framework package before 2026-11-14, delete
> `packages/framework-arduinoespressif32` from your PlatformIO folder
> (`~/.platformio`) once: the registry rebuilt it that day with `-Os`, and the
> older copy, which PlatformIO keeps, builds larger images. With another ESP32
> platform installed too, 8.0.0's folder is
> `framework-arduinoespressif32@4.30312.x`. A project still on
> 7.1.3 keeps building.

### Added

- WebUI: when three updates in a row get no answer, or an HTTP error (6 s),
  the page shows `Device unreachable — retrying…` under the header, announced
  to a screen reader, and dims the cards; both go at the first update that
  arrives. The banner moves the page and the menu down rather than covering
  them; for it, `embed_webui.py` keeps the spaces around `+` in the CSS it
  embeds, which a `calc()` needs. A request still unanswered after 1 s, as when the device is unplugged
  or off the WiFi, counts as no answer, so the banner shows about as fast
  unplugged (9 s at most) as when the connection is refused. A slow answer is
  still drawn when it comes, and clears the count: a request is asked anew only
  once it is 6 s old (20 s for the page's first load). A broken live stream is now dropped at
  its first error, so the page goes back to asking every 2 s instead of
  waiting on it silently; a stream left open but silent counts a missed
  update each 2 s tick and asks the device itself before the third. A page
  holds one live stream at most, however many answers carry the hint.

### Fixed

- WebUI: turning the access point off with a page open no longer goes through
  `AsyncEventSource::close()`, which in ESPAsyncWebServer 3.12.1 reads a page it
  has just freed (#591). `closeAllConnections()` closes each open page on its
  own, a page past `WEBUI_MAX_WS_CLIENTS` too.
- Docs: the ESP32 snippets of the README and the getting-started page set
  `build_flags = -DCORE_DEBUG_LEVEL=3` beside their `build_unflags`, so a
  sketch built with them keeps its information and warning lines; the
  getting-started snippets also name `min_spiffs.csv`, which the page's
  FullStack sketch needs to fit.

- System: an empty stored access point password (`wifi_ap_pass`, stored by
  any save of the WiFi page up to 2.14.1) no longer replaces the firmware's
  `apPassword`, so the rescue access point opens on a device set up before
  the update. A stored non-empty password is still the one used (#575).
- System: a slow MQTT broker no longer gets two connection attempts in one loop turn when Wi-Fi connects, which could restart the device through the loop watchdog; `MQTTComponent::attemptedThisTurn()` reports a turn's attempt (#578).
- RemoteConsole: a console client that takes no more, as when the device runs
  out of memory with the console open, is dropped at the first write that
  fails, whether a log line, the answer to a typed command or its prompt. It
  gets nothing more, not even the core's own `write(): fail on fd …` report,
  and the next `loop()` drops it with `Client dropped: #<id> took no more
  lines`. That one failed write still stops `loop()` for about 10 s on ESP32
  for each such client, one after the other, so up to 30 s with three (#556).
- `WebUIOnly` example: the `WebUI available at:` line now gives the address
  the router gave when the device is on the home network, and the access
  point's address only when it runs its own access point. It always printed
  `http://192.168.4.1` before.
- ESP32 on `espressif32@8.0.0` (Arduino core 3): MQTT looks the broker's
  name up through lwIP's `getaddrinfo()` instead of the core's
  `NetworkManager::hostByName()`. The core's lookup cleared lwIP's DNS cache
  with no lock the first time a name was asked after the addresses changed (a
  join, a Wi-Fi lost and back); while the clock's own lookup was under way, a
  device with MQTT to a broker by name and NTP on then crashed on about one
  start in six (`assert failed: udp_new_ip_type ... Required to lock TCPIP
  core functionality!`). Over TLS the certificate is still checked against
  the broker's name. Core 2 and ESP8266 are unchanged (#577).
- WiFi: beside the rescue access point (`rescueAPDelay`), on an ESP32 built
  with ESP-IDF 5.3 or later (`espressif32@8.0.0`), a search for the lost
  network now returns to the access point's channel for 150 ms (30 ms before)
  between two channels: a join started during a search works at the first try
  more often on an ESP32 (joins from another ESP32: 25 of 26 against 2 of
  10), but can still be refused: try again; on an ESP32-C3, not measurably
  (14 of 33 against 7 of 33, see the entry on rarer searches below). Such
  a search takes about 4.5 s instead of 2.9 s; the page's network list, up to
  about 7.9 s instead of 5.1 s. The scan parameters in place before, the
  application's own included, come back as the access point closes (with the
  next connection attempt if the radio is busy then); parameters set while
  it is open are overwritten. A search with no access point open is
  unchanged.
  `HAL::WiFiHAL::connect()` takes a third argument for it, `keepAPHeard`,
  false by default, and `HAL::WiFiHAL::keepAPHeardWhileSearching(false)`
  restores them without a connect.
- WiFi: beside the rescue access point (`rescueAPDelay`), a client that joins
  it while the device searches for its lost network now ends that search at
  once (a `disconnect()`), so that the rest of the join (its handshake, its
  address, the page) happens with the radio on the access point's channel;
  not once the station is linked to its network, its address got or not
  (`HAL::WiFiHAL::isLinked()`, new). The next search starts as soon as nobody
  is on the access point (one rescue delay later while someone stays), and a
  join never ends it: a client that keeps joining and leaving ends one search
  at most. A search started with someone already on it (new settings saved
  through the page), or running when the access point opens, is left to
  run (#555).
- WiFi: beside the rescue access point (`rescueAPDelay`) with nobody on it,
  the device now looks for its lost network 150 s apart instead of every
  60 s: the first search about a minute after the access point opens, then
  4 at most in ten minutes instead of about 10. On an ESP32-C3 a join
  started during a search was still refused about one time in two (19 of
  33), one between two searches never (29 of 29), so most joins now land
  between two searches. **A network that comes back while the access point
  is open may now take up to 3 minutes to be joined** (44 to 62 s before);
  the access point then closes. With someone on the access point, and after
  a search a join ended, the searches are as before (#555).
- WiFi: a connection that loses its address while the ESP32 core leaves its
  status at "connected" (the network ends it with reason 2, "authentication
  expired", seen with a phone on the board's access point) is now a loss:
  `isSTAConnected()` says disconnected within a second, the station leaves
  and joins again within the reconnect interval (about 116 s before), and
  the rescue access point counts the outage from the loss. Other losses are
  handled as before (#621).

## [2.14.1](https://github.com/JN0V/DomoticsCore/compare/v2.14.0...v2.14.1) (2026-12-23)


### Bug Fixes

* **core:** the 2.5.0 note's "13 entities" was never derived and no longer holds: the EventBus caps its queue by bytes (QueueCost::kBudgetBytes, 32 MQTT publish events: 26 272 B on ESP32, 26 656 B on ESP8266), not by entities, and a connect queues a few events, not one per entity ([5a2ea81](https://github.com/JN0V/DomoticsCore/commit/5a2ea815117522243c014c8fb2570cf624d37e76))
* **domoticscore-core:** drain the shutdown-start poll ([#322](https://github.com/JN0V/DomoticsCore/issues/322)) ([db4217d](https://github.com/JN0V/DomoticsCore/commit/db4217de2c6dde204e8174b328091d59a6ebcc68))
* **domoticscore-webui:** webUI: QuickControls is a location the ([#278](https://github.com/JN0V/DomoticsCore/issues/278)) ([0db2e21](https://github.com/JN0V/DomoticsCore/commit/0db2e21efb7a97138794a22062cc729b5c695f00))
* **domoticscore:** define the webui update buffer once ([#329](https://github.com/JN0V/DomoticsCore/issues/329)) ([086aee9](https://github.com/JN0V/DomoticsCore/commit/086aee9d17604b75520b298b506edce644c7a70f))
* generated WebUIAssets.h is a gitignored input the host ([#314](https://github.com/JN0V/DomoticsCore/issues/314)) ([e7a57b6](https://github.com/JN0V/DomoticsCore/commit/e7a57b61eb1537f264a15f9a64c2364a869fdccc))
* shrink four ESP8266 stack frames under 1024 B ([#333](https://github.com/JN0V/DomoticsCore/issues/333)) ([39e8ae3](https://github.com/JN0V/DomoticsCore/commit/39e8ae3b3415bebc7d4ed3c19dfe59d1f89acd16))
* **tools:** count code lines only in the file size check ([#323](https://github.com/JN0V/DomoticsCore/issues/323)) ([4ac3fca](https://github.com/JN0V/DomoticsCore/commit/4ac3fcac846ca9bb0b2b736014e562e6b79ec60b))

## [2.14.0](https://github.com/JN0V/DomoticsCore/compare/v2.13.0...v2.14.0) (2026-11-25)


### Features

* **domoticscore-core:** the queue's high-water mark reaches no ([#254](https://github.com/JN0V/DomoticsCore/issues/254)) ([b4505c8](https://github.com/JN0V/DomoticsCore/commit/b4505c8db9b6515015b5c8f9e1c18427f7b9a1b2))


### Bug Fixes

* **core:** an event bus id is never 0 nor one still in use ([#225](https://github.com/JN0V/DomoticsCore/issues/225)) ([00c3b74](https://github.com/JN0V/DomoticsCore/commit/00c3b74f1ec6496d2cba6d5ff9616e91e7d1bba9))
* **domoticscore-led:** LED library.json uses ^1.3.0 constraint ([#285](https://github.com/JN0V/DomoticsCore/issues/285)) ([5d38b3a](https://github.com/JN0V/DomoticsCore/commit/5d38b3a3f927687164eb4aad59756b707f9be82d))
* **domoticscore:** core: what the EventBus byte budget does not ([#257](https://github.com/JN0V/DomoticsCore/issues/257)) ([90a4949](https://github.com/JN0V/DomoticsCore/commit/90a4949cabc1df680cbbcaa23795d547fef935b8))
* **domoticscore:** HA: three costs on the command path left by ([#251](https://github.com/JN0V/DomoticsCore/issues/251)) ([9899138](https://github.com/JN0V/DomoticsCore/commit/989913887667cee16314dd26c407a4ec8f77f2e1))
* **domoticscore:** MQTT: what a dropped link still gets wrong ([#262](https://github.com/JN0V/DomoticsCore/issues/262)) ([cfc5f6e](https://github.com/JN0V/DomoticsCore/commit/cfc5f6e7bfbdea00ebfdfb1ed5ea4a1ce5920667))
* **domoticscore:** remoteConsole nextClientId wraps after 4B ([#241](https://github.com/JN0V/DomoticsCore/issues/241)) ([de3ac38](https://github.com/JN0V/DomoticsCore/commit/de3ac3864ff15b87a598b9401a97a1ca5175f3c8))
* HA headers rely on transitive Logger.h include ([#245](https://github.com/JN0V/DomoticsCore/issues/245)) ([3059c7e](https://github.com/JN0V/DomoticsCore/commit/3059c7ef0eb25170000087fdc444491d6cb8e38f))
* **ha:** drop MQTT subscriptions on shutdown, republish on re-enable ([#228](https://github.com/JN0V/DomoticsCore/issues/228)) ([8b428be](https://github.com/JN0V/DomoticsCore/commit/8b428be9be51c616c295e7b56f59ea6544004608))
* hardcoded fallback versions in getWebUIVersion drift ([#276](https://github.com/JN0V/DomoticsCore/issues/276)) ([e945632](https://github.com/JN0V/DomoticsCore/commit/e94563214ad29a702ba3e5846751f0eacb15b483))
* **ha:** shutdown publishes nothing while MQTT is down ([#221](https://github.com/JN0V/DomoticsCore/issues/221)) ([5dd26e9](https://github.com/JN0V/DomoticsCore/commit/5dd26e9431ced9133e885f1ed5458ae534a0c168))
* homeAssistant: what shutdown publishes never leaves the ([#260](https://github.com/JN0V/DomoticsCore/issues/260)) ([1070a71](https://github.com/JN0V/DomoticsCore/commit/1070a71438859182886bcd2538136a9c9245460a))
* **led:** keep a disabled LED dark on the next update tick ([#227](https://github.com/JN0V/DomoticsCore/issues/227)) ([b035b6a](https://github.com/JN0V/DomoticsCore/commit/b035b6a0b7564d5fbda066a1b288e3c0075c5b5a))
* **led:** read 1 and on as true, refuse unknown booleans ([#223](https://github.com/JN0V/DomoticsCore/issues/223)) ([5b10132](https://github.com/JN0V/DomoticsCore/commit/5b101320271930c1790aabe8c22270cfeec44331))
* **led:** the LED dropdown follows LEDs added or renamed ([#222](https://github.com/JN0V/DomoticsCore/issues/222)) ([160c57b](https://github.com/JN0V/DomoticsCore/commit/160c57b57507314c65f57f1b6c7d75eda559fa10))
* **mqtt:** cap event payloads at 640 bytes; Home Assistant documents of 640 to 699 bytes are now refused and inbound messages are cut at 639 bytes ([f894e52](https://github.com/JN0V/DomoticsCore/commit/f894e52fa76b8a4f243f3d696d3bc80ad33d9479))
* **ota:** a chunk past the cap answers Firmware too large ([#224](https://github.com/JN0V/DomoticsCore/issues/224)) ([a775744](https://github.com/JN0V/DomoticsCore/commit/a7757441ec0b177b31f86e1611e6bc295cd64e1d))
* **storage:** changes public API: StorageComponent copy and move assignment are deleted (copy and move construction still work), so a copied or moved component keeps a correct metadata.name; construct a new instance instead of assigning ([d5c4eb7](https://github.com/JN0V/DomoticsCore/commit/d5c4eb747bac75c152e252a5a2345b093863bcf8))
* **storage:** never cache a default as a stored value ([#226](https://github.com/JN0V/DomoticsCore/issues/226)) ([1ee8cb2](https://github.com/JN0V/DomoticsCore/commit/1ee8cb20a285640f7cc9a08167a37f3c885135bf))
* **systeminfo:** removes public API: SystemMetrics::cpuLoad and the cpu_load WebUI field and chart are gone, as they measured heap churn, not CPU use, and no HAL idle-time measure replaces them; delete reads of cpuLoad, the System Metrics dashboard shows memory only ([9ed2d12](https://github.com/JN0V/DomoticsCore/commit/9ed2d12d42a5537de141d09a980303817a478336))
* **test_heap_esp8266:** ESP8266 heap measurements: getDelta on ([#253](https://github.com/JN0V/DomoticsCore/issues/253)) ([bdde459](https://github.com/JN0V/DomoticsCore/commit/bdde45983ac8c4587eb7a57595bccc2a11011ea2))
* **webui:** close WebSocket connections on the shared access-point event topic, no longer a string copied from Wifi ([55eb812](https://github.com/JN0V/DomoticsCore/commit/55eb8125467c8755ed330ba67cd23f2c93eeac8c))
* **webui:** flash-string helpers come from WebResponse_HAL.h, so WebUI.h builds on the host without a pgmspace.h mock ([c499038](https://github.com/JN0V/DomoticsCore/commit/c4990381fa4930d2a8201996021241ef7d16e151))
* **webui:** stream a context schema with the one serializer the schema uses, answering 500 instead of a truncated 200 when it stalls ([661b01a](https://github.com/JN0V/DomoticsCore/commit/661b01aad061d1d623f5598b14706efeea747cdc))

## [2.13.0] - 2026-10-03

> **This minor release removes public API.** Each removal had no caller in the
> library and did nothing it promised; the break is at compile time.
>
> - **WebUI**: `WebUIPresentation`, `WebUIContext::presentation`, the fifth
>   `WebUIContext` constructor argument and `WebUIContext::gauge()` /
>   `graph()`. Delete the argument; use `dashboard()` or a
>   `WebUILocation::ComponentDetail` constructor. The schema JSON no longer
>   carries `"presentation"`: a context is drawn by its location and each value
>   by its field type, and a new kind of display is a new `WebUIFieldType`.
> - **WebUI**: `BaseWebUIComponents::selectDropdown()` and `radioGroup()`.
> - **Core**: `ComponentConfig`, `ConfigParam`, `ConfigType`,
>   `ValidationResult`. `ComponentConfig::digitsOnly()` is now
>   `Utils::digitsOnly()` in `DomoticsCore/StringParse.h`.
> - **Core**: `MemoryManager::getBufferSize()`, `shouldEnable()`,
>   `getWsUpdateInterval()`, `getChartHistoryPoints()`, `getCurrentFreeHeap()`,
>   `isCriticalMemory()`, the `BufferType` and `Feature` enums; `ProfileLimits`
>   keeps `maxWsClients` only.

> **Behaviour that changes on update:**
>
> - An **ESP8266** System's default access point was named `<name>-00000000`
>   on every board; it is now `<name>-XXXXXXXX` from the chip id, so two boards
>   sharing a name no longer broadcast one SSID. A stored empty AP SSID now
>   gets the same name as registration (upper case, eight digits), and a name
>   over 23 characters is cut so the SSID fits.
> - `StorageConfig::readOnly` now refuses every write on every platform; on
>   ESP8266 a read-only namespace used to be written.
> - `MQTTComponent::topicMatches()` follows MQTT 3.1.1: `a/#` matches `a`, a
>   filter starting with a wildcard no longer matches `$` topics, and a
>   malformed filter or an empty string matches nothing.
> - `SystemInfoConfig::enableDetailedInfo` and `enableMemoryInfo` now hide
>   their fields in the WebUI; they were ignored.
> - `WifiConfig::reconnectInterval` and `connectionTimeout` are now applied
>   (0 keeps the current value); they were ignored.

### Added

- A path a WebUI context declares with `withAPI()` now answers `GET` with
  `{contextId: data}` for each context declaring it, behind the same
  authentication; writes stay on `POST /api/ui/action`. An explicit route on
  the same path keeps it.
- `HAEntity::describeCommand()` and `echoesCommandAsState()`, defaulted, for
  an entity that parses its commands or echoes them as state.
- `SystemHelpers::defaultApSsid()` and the public `System::MIN_HEAP_POST_INIT`.
- The WebUI front end (`app.js`) runs in jsdom in CI.

### Fixed

- **ESP32 in AP mode**: WiFi scans that succeeded were reported as failed,
  most of them, because the Arduino core gives up after 6 s and the SDK needs
  6-8 s with an AP running. They are now delivered; a scan that really fails
  is reported at 15 s, one never answered is given up at 20 s, a blocking
  scan is refused while an async one runs, and a scan the SDK refuses to start
  answers `Scan did not start`.
- WebUI: the update buffer was read outside its lock by the poll handler and
  the SSE broadcast, which could send one client the other's document.
- WebUI: the SSE source was deleted twice when a `WebUIComponent` was
  destroyed.
- The WiFi fallback paths that persist `autoConnect = false` no longer save
  the default timing over the configured one.

### Changed

- `topicMatches()` allocates nothing.
- `System::begin()` is split into its steps; behaviour and messages unchanged.

### Known issues

- SSE events can arrive interleaved when `wsUpdateInterval` is well under a
  second; not seen at the 5 s default.
- A context placed with `quickControl()` is not drawn by the page.

## [2.12.1] - 2026-10-02

> **On ESP8266, local time now follows the configured timezone.** It never
> did: the SNTP client was started with `configTime(0, 0, ...)`, which resets
> the C library's zone to GMT, so every ESP8266 ran on UTC whatever the
> timezone, DST included. After updating, an ESP8266 configured for Paris
> reads two hours later in summer. `getUnixTime()` is unchanged.

### Fixed

- `NTPComponent::getGMTOffset()` and `getISO8601()` were an hour short during
  DST on every platform (`14:00+01:00` for 14:00 CEST); an offset under an
  hour west of UTC printed as positive (`+00:30` for `-00:30`).
- Shortening the NTP server list no longer leaves the removed servers polled.
- Configuring more than three NTP servers logs a warning: the client uses three.
- `library.properties` declares its dependencies and carries the release's
  version; it had stayed at 2.0.0.

### Changed

- Tests: the native heap measurements no longer count glibc's tcache or the
  tracker's own checkpoints, and native suites run through `env`, so on Linux
  and macOS hosts only.

## [2.12.0] - 2026-10-01

> **An ESP8266 System with fifteen Home Assistant entities or more no longer
> reboots at every broker connection** — the known issue 2.11.0 announced.
> `publishDiscovery()` used to send every discovery document at once; it now
> starts a pass, and `loop()` sends one document per call.
> `ha/discovery_published` fires after the last one, no longer from inside
> the call.

> **MQTT over TLS connects, verified against a CA the firmware carries.**
> Set `MQTTConfig::caCert` (or `SystemConfig::mqttCaCert`) to the broker CA's
> PEM, in static storage: it is kept by pointer. Without one, TLS attempts no
> connection, says why in `getLastError()`, and the settings card refuses to
> turn it on. There is no insecure mode. The broker's certificate must name
> it as the device addresses it — an IP address needs a `DNS:` entry too. On
> ESP8266 the broker must accept the TLS max fragment length extension, and
> NTP must have synced (certificate dates are checked); the ESP32 core does
> not check certificate dates.

### Added

- **`MQTTConfig::caCert`**; **`SystemConfig::mqttUseTLS`** and **`SystemConfig::mqttCaCert`**.
- **`HomeAssistantComponent::isDiscoveryPending()`**.
- **`HAL::MQTT::MQTTClient::lastTlsError()`** (default: none; a custom client may override it).

### Changed

- `HomeAssistantComponent::publishDiscovery()` is asynchronous, as above;
  `removeDiscovery()` cancels a pass still running. `discoveryCount` counts the
  passes requested.
- A failed TLS handshake puts the library's reason in `getLastError()`, prefixed
  `TLS: `; a successful connection clears `getLastError()`.

### Fixed

- The native test stub reads JSON into `String` as ArduinoJson does on the
  boards: a missing or `null` key falls back to the default of `| String(...)`.

## [2.11.0] - 2026-09-28

> **`MQTTComponent::publish()` no longer waits on the network.** On a slow or
> lossy link it used to hold `loop()` until the broker acknowledged earlier
> data — up to seconds on ESP32 and ESP8266 alike. The socket is now asked
> first: a message it cannot take without waiting is queued and sent from a
> later `loop()`, in the order it was published. `publishNow()` and
> `publishBinary()` return `false` instead of waiting.

> **The publish queue now has a byte budget as well as `maxQueueSize`.**
> `HAL::MQTT::kQueueByteBudget` is 8 KB on ESP8266 and 32 KB on ESP32
> (`-DDOMOTICS_MQTT_QUEUE_BYTES=<bytes>` overrides it); a message that would
> exceed it is refused, logged and counted in `publishErrors`, as past
> `maxQueueSize`. **`maxQueueSize = 0` now removes only the count limit** — the
> byte budget still applies. On a link durably slower than the application
> publishes, messages are refused rather than queued without bound; before,
> an ESP8266 could run out of heap.

### Added

- **`MQTTComponent::getQueuedBytes()`** and **`HAL::MQTT::MQTTClient::canWrite(packetLength)`**
  (default `true`; a custom client may override it).

### Changed

- Messages published while others are queued go out after them.

### Known issue

- **An ESP8266 System with about fifteen Home Assistant entities or more
  reboots at every broker connection** (`last failed alloc (830)` during the
  discovery burst). This predates 2.11.0 and is tracked; keep an ESP8266
  build to fewer entities meanwhile.

## [2.10.0] - 2026-09-28

> **This release removes public API**, as the note above allows a minor release
> to do when it says so here. `HAL::OTAUpdate::requiresBuffering()`,
> `hasPendingData()`, `hasBufferOverflow()` and `processBuffer()` are gone from
> all three OTA HALs: they returned `false` or `0` on every platform since the
> ESP8266 moved to direct writes. And `OTAComponent::triggerUpdateFromUrl(url, 0)`
> or `(url, NULL)` no longer compiles — the new digest overloads make it
> ambiguous; write `false`.

> **A wrong WebUI password now makes its address wait** before its next attempt
> is read: 1 s, doubling to `WebUIConfig::authDelayMaxMs` (8 s by default,
> `0` turns it off), four addresses remembered, forgotten after a minute. Inside
> the wait a request is answered `401` without its credentials being read, so
> the right password sent too early is refused and must be sent again. This
> covers every route, the OTA upload included. A request with no credentials
> does not count.

> **ESP32: a manual OTA upload no longer fails to activate** with
> `Could Not Activate The Firmware` when SystemInfo is running. Its 5 s metrics
> refresh verified the whole running image through the flash mapping the
> commit needed at the same moment; about one upload in four failed on our
> bench, and a retry worked. The sketch size is now read once per boot.

### Added

- **`OTAComponent::triggerUpdateFromUrl(url, sha256, force)`** (and a
  `const char*` overload): the downloaded image is checked against the digest
  before it is committed. **`OTAConfig::requireDownloadHash`** (default `false`)
  refuses a URL install, triggered or from a manifest, that carries none.
  `POST /api/ota/update` takes an optional `sha256` body parameter.
- **`WebUIConfig::authDelayMaxMs`**, and **`DomoticsCore::Utils::AuthDelay`**
  in Core: the per-address wait the remote console and the WebUI now share.

### Changed

- **The OTA upload routes check credentials through
  `WebUIComponent::authorize()`**, once per upload, instead of three inlined
  copies.
- **RemoteConsole requires Core ≥ 1.13.0.** Its console `auth` wait is
  unchanged.

### Removed

- The four OTA HAL buffering functions listed at the top of this entry, and
  the dead `loop()` branch that called them.

### Fixed

- **ESP32: OTA commit failing on a concurrent `ESP.getSketchSize()`**
  (`bootloader_mmap: tried to bootloader_mmap twice`) — see the top of this
  entry. `HAL::Platform::getSketchSize()` is read once per boot.

## [2.9.0] - 2026-09-27

> **Discovery documents no longer state what Home Assistant already assumes.**
> A payload key equal to Home Assistant's default for an absent key is left out:
> `pl_avail`/`pl_not_avail` on every entity, `pl_on`/`pl_off` unless changed,
> `stat_on`/`stat_off` on switches, `pl_prs` unless changed, `bri_scl` and
> `brightness` on lights, and on the alarm panel a `cod_*_req` that is `true` and
> a `sup_feat` listing all six features. Every document is at least 45 characters
> shorter, and **a panel requiring a code for everything, refused whole at 741
> characters, now fits and is published** (591 on a 32-character node id). The
> defaults are the new `HAPayload` constants, which the MQTT Last Will and
> `setAvailable()` publish. A consumer reading these keys from the broker should
> apply Home Assistant's defaults when they are absent.

> **`WifiComponent::scanNetworks()` releases the SDK's result list before
> returning.** The vector it fills holds every result; `HAL::WiFiHAL::getScannedSSID()`
> and `getScannedRSSI()` read nothing afterwards. The list used to stay allocated
> until the next scan — 408 bytes for five networks on an ESP8266.

> **`POST /api/components/enable` answers once the request is queued.** The
> component's `begin()` or `shutdown()` now runs in the WebUI's `loop()`, not on
> the web server's task, so `success: true` means queued; a full queue answers
> `false`. The bundled page waits until `/api/components` reports the change.

### Added

- **`HomeAssistant::HAPayload`** (`AVAILABLE`, `NOT_AVAILABLE`, `ON`, `OFF`,
  `PRESS`) and **`kAllAlarmFeatures`**.
- **`const char*` overloads of `IComponent::emit()` and `EventBus::publish()`**:
  the topic is copied once, into the queued event.

### Changed

- **A Home Assistant button honours `useAvailability`** and publishes its
  `entityCategory` and `jsonAttributesTopic`, which it used to drop.
- **`HALight::handleCommand()` reads the bare brightness** Home Assistant's
  default schema sends (`0`–`255`, `state` following it), and refuses JSON that is
  not an object and a brightness off the scale, which it used to accept.
- **Fewer allocations on hot paths**: an OTA progress event, published once a
  second through an upload, 9 → 4 on the host; a publish with a `const char*`
  topic 5 → 2.
- **The provider registry is locked** for the HTTP handlers that read it and the
  loop that changes it.

### Fixed

- **Home Assistant: every brightness sent from Home Assistant was read as 255**
  (BUG-87), and a panel's `true` requirements and full feature list restated
  defaults (BUG-89), a button dropped its category (BUG-90), every document
  restated the default payloads (BUG-68).
- **WebUI: switching a component from the page ran its lifecycle on the web
  server's task** (BUG-25).
- **WiFi: the synchronous scan kept the SDK's list** (MEM-6).
- **OTA: a status event regrew an unreserved `String`** (MEM-5).
- **Core: a `const char*` topic was copied up to three times per publish**
  (MEM-9).
- **The shipping `esp32dev` build compiles without a warning**: eleven C++17
  inline variables removed from headers built at `gnu++14` (CI-20).

### Component versions

Core 1.11.1 → 1.12.0, HomeAssistant 2.4.1 → 2.5.0, WebUI 1.10.2 → 1.11.0, Wifi
1.6.1 → 1.7.0 (minor); MQTT 1.8.0 → 1.8.1, OTA 1.10.0 → 1.10.1 (patch). LED,
NTP, RemoteConsole, Storage, System and SystemInfo are unchanged.

## [2.8.0] - 2026-09-25

> **Corrective: an MQTT client id stored empty no longer reaches the broker as
> an empty id.** A settings save with the Client ID field blank stored `""`, the
> next boot loaded it over the default, and the broker invented a new id at every
> connection. A reconnection then never took over the previous session: the dead
> one's retained `offline` arrived after the new `online`, and Home Assistant
> showed the device unavailable after every reboot, dropping the commands sent to
> it. An empty client id now means the generated one wherever it comes from, and
> keep-alive, which a broker loaded from storage left at 15 s, is set at every
> connection.

> **Settings changed from a card now reach the live session.** A change to the
> broker, port, credentials, client id, TLS, keep-alive or Last Will while
> connected closes the session cleanly and reopens it within a loop, where it used
> to wait for the next dropped link. The default Last Will topic follows a new
> client id, and Home Assistant follows the will. **Turning TLS on from the card
> now really switches the transport** — and neither platform client is given a
> CA, so a device then stays off a TLS broker until the field is turned back off.

> **`SystemConfig::ntpServer` and `ntpTimezone` now take effect.** They were
> documented and read by nothing; a sketch that set them gets what it asked for.
> The timezone default becomes `"UTC0"`, the POSIX form of the `"UTC"` it replaces.

### Added

- **Card edits that were lost at reboot are persisted**: MQTT TLS and Last Will
  (`mqtt_tls`, `mqtt_lwt_en`, `mqtt_lwt_topic`, `mqtt_lwt_msg`), Home Assistant
  manufacturer, model and area (`ha_area`), OTA firmware URL and auto-reboot
  (`ota_url`, `ota_reboot`).
- **`OTAWebUI::setConfigSaveCallback()`**, which the System composition uses to
  store the OTA card's fields.

### Changed

- **A stored empty value no longer replaces the configured one** where empty only
  means "the default": the MQTT client id and Last Will topic, the Home Assistant
  node id, device name and discovery prefix, the WebUI theme, colour, username and
  password, the NTP timezone, the device name. A cleared broker, username, password
  or descriptive field still stands.
- **Settings cards refuse an empty value that would win at every boot**: Home
  Assistant's node id, discovery prefix and device name; the WebUI's theme (now
  `dark`, `light` or `auto` only), colour and username.
- **`MQTTComponent::setConfig()` normalises as the constructor does**: empty
  client id generated, empty will topic `{clientId}/status`, `lwtQoS` clamped to 2.

### Fixed

- **MQTT: a client id stored empty connected as an empty id** (BUG-73, HIGH). See
  the note above.
- **MQTT: keep-alive was applied in `begin()` only** (BUG-74).
- **MQTT: the default will topic did not follow a new client id; a session setting
  changed while connected waited for the next reconnection; an empty will topic
  reached CONNECT; a QoS of 3 passed `setConfig()`; `useTLS` was never applied
  after construction** (BUG-75 to BUG-79).
- **System: a rename from the SystemInfo card was reverted by the next WebUI
  settings save** (BUG-80).
- **NTP: turning NTP off in the card left the client setting the clock, and
  `setConfig()` restarted a component `shutdown()` had stopped** (BUG-72).
- **OTA: a check interval changed after `begin()` was not rescheduled** (BUG-84).

### Component versions

MQTT 1.7.0 → 1.8.0, OTA 1.9.1 → 1.10.0, System 1.8.0 → 1.9.0, HomeAssistant
2.4.0 → 2.4.1, NTP 1.4.1 → 1.4.2, WebUI 1.10.1 → 1.10.2, Storage 1.6.0 → 1.6.1
(the native stub only). Core, LED, RemoteConsole, SystemInfo and Wifi are
unchanged.

## [2.7.1] - 2026-09-25

> **Corrective: the ESP32 console history goes back down, from 150 lines to
> 64.** 2.7.0 tripled it without saying so, and because the buffer fills as lines
> arrive, a device upgraded to 2.7.0 showed its free heap settling about 23 KB
> lower over the following hours — measured in production, not a leak. The
> history now holds 11.8 KB full instead of about 32 KB, is allocated once, at the
> first line, and a line that replaces a longer one no longer keeps the longer
> one's buffer. `RemoteConsoleConfig::bufferSize` still overrides the default;
> a large value is now one block taken early rather than a vector grown by
> doubling. ESP8266 stays at 20.

> **On ESP32, the WebUI and NTP no longer abort a device started with no network
> interface.** Both reached lwIP from `begin()`, which ESP32 only has once a
> network interface exists, so a firmware with either of them and no WiFi
> component boot-looped. Every shipped composition registers WiFi first and never
> saw it. Both now ask `HAL::canOpenServer()` and start from `loop()` when an
> interface appears, as the console has since 2.7.0. Two consequences, visible only
> on such a device: the WebUI may not be listening yet when `begin()` returns,
> and `NTPComponent::syncNow()` returns `false` until the SNTP client has started.

### Changed

- **`HAL::canOpenServer()` moves from Wifi's `WiFiServer_HAL.h` to Core's
  `Platform_HAL.h`**, same name and namespace. `WiFiServer_HAL.h` includes
  `Platform_HAL.h`, so existing callers compile unchanged.
- **ESP32 console history default 150 → 64 lines**, reserved once at the cap
  (BUG-70). See the note above.

### Fixed

- **RemoteConsole: an overwritten history line kept its predecessor's larger
  buffer**, so a history tended towards its capacity times the longest line each
  slot ever held. On ESP32 a moved-into `String` keeps its buffer when the new
  content fits, so the slot is now rebuilt.
- **WebUI: the HTTP server started before any network interface aborted an
  ESP32** (BUG-69). See the note above.
- **NTP: the SNTP client started before any network interface aborted an ESP32**
  (BUG-71). See the note above.

### Component versions

Core 1.11.0 → 1.11.1, NTP 1.4.0 → 1.4.1, RemoteConsole 1.7.0 → 1.7.1, WebUI
1.10.0 → 1.10.1, Wifi 1.6.0 → 1.6.1. HomeAssistant, LED, MQTT, OTA, Storage,
System and SystemInfo are unchanged.

## [2.7.0] - 2026-09-24

> **A device in the field can now read what the platform itself wrote.** The
> remote console carried this framework's `DLOG_*` lines and nothing else, so
> the Arduino core's, the vendor SDK's and ESP-IDF's own messages went to a UART
> nobody is holding — which is how a production OTA failure lost its cause. A
> `CoreLog` HAL captures them into a fixed intake, drained in `loop()` and served
> under a `PLATFORM` tag. Two sinks are needed on ESP32 and they carry different
> lines; on ESP8266 the SDK's narration is off at the source, because
> `HardwareSerial::begin()` turns it off, and `core on` is what makes those lines
> exist at all.

> **`RemoteConsoleComponent::getServer()` can return `nullptr` after a successful
> `begin()`.** A listening socket needs lwIP, which ESP8266 has from boot and
> ESP32 gets with its first network interface. Opening before that stopped an
> ESP32 inside `tcpip_send_msg_wait_sem` and boot-looped it, so `begin()` now
> asks `HAL::canOpenServer()` and `loop()` opens the server when a stack appears.
> Code that reads `getServer()` straight after `Core::begin()` sees the
> difference; nothing that waits for the port does.

> **An alarm panel's discovery document lost seven keys, and no behaviour changes
> with it.** `pl_arm_home`, `pl_disarm` and the five others carried the values
> Home Assistant already assumes when the key is absent — 188 characters at six
> arm modes, which is exactly the headroom a code-less panel lacked. A code-less
> panel with every arm mode was 740 characters against a 699-character field and
> was refused whole; it is 552 now. A native test holds the seven
> `AlarmPanelCommand` constants equal to the payloads Home Assistant documents,
> which is where the agreement lives now.

> **Omitted from this entry when it was published, and added on 2026-09-25: the
> console's history grew threefold.** `DOMOTICS_LOG_BUFFER_SIZE` went from 50 to
> 150 entries on ESP32 and from 5 to 20 on ESP8266. The buffer fills as lines
> arrive, so the cost appears hours after boot rather than at it: about 22 KB
> more resident heap on a full ESP32 buffer of platform-length lines, measured on
> a board, and seen in production as a free heap settling 23 KB below 2.6.1's.
> It is not a leak, and it is roughly 2.5 KB on ESP8266. `bufferSize = 50` on
> ESP32, or `5` on ESP8266, restores 2.6.1's figure today; the next release lowers
> the ESP32 default to 64.

### Added

- **The platform's own log lines reach console clients** — `CoreLog_HAL.h` in
  Core, with a mechanism per platform, and `RemoteConsoleComponent` draining it
  in `loop()` under the `PLATFORM` tag. The level is read from the shape of the
  line, so an ESP-IDF or Arduino core error stays greppable as one. A full
  intake refuses the newest line and counts it; the drops are reported once a
  minute.
- **The `core` console command** — reports the capture's slots, drops and skips,
  and on ESP8266 `core on` / `core off` switches the SDK's narration, which
  costs about a line a second while a join fails.
- **`HAL::canOpenServer()`** in `WiFiServer_HAL.h` — whether a listening socket
  can be opened yet, answered by each platform: always on ESP8266, and on ESP32
  the count of network interfaces, so a device on a transport other than WiFi
  counts as well.

### Changed

- **The telnet server may open from `loop()` rather than from `begin()`.** See
  the note above. A console shut down at runtime keeps its port closed.
- **The alarm panel publishes no `pl_*` key.** See the note above.
- **A discovery topic too long for the MQTT event field is refused, not cut**
  (BUG-13). The builders report the length they needed and the publish sites
  refuse what does not fit, counted like a refused payload. Raising the
  component's own buffer would have been inert — the ceiling is MQTT's
  128-byte topic field.

### Fixed

- **HomeAssistant: a code-less alarm panel could not be armed at all** (BUG-63,
  HIGH), filed from a consumer's production panel. `cod_arm_req` was omitted
  when it was `false`, and Home Assistant reads an absent `code_*_required` as
  `true` — the library's default and Home Assistant's were opposites, and the
  wire could not tell `false` from missing. The entity was created, reported
  state, showed available, disarmed normally, and could not be armed from the
  interface, with `code_format` null so the card could not even offer a keypad.
  Both requirement keys now leave the gate and `cod_trig_req` follows the
  `Trigger` feature.
- **HomeAssistant: a foreign MQTT topic was reported as an error, twice per
  message** (BUG-62). A shared client hands the component everything it
  receives; topics outside the discovery prefix are now dropped before the
  parse.
- **RemoteConsole: an ESP32 console started before the network stack aborted the
  board** (BUG-67). See the note above. Red-then-green on a WROOM-32D.
- **ESP8266: the core-log capture asked for IRAM by a spelling the Arduino core
  deprecated**, which warned at every use and buried anything real in the build
  output.

### Component versions

Core 1.10.0 → 1.11.0, HomeAssistant 2.3.0 → 2.4.0, RemoteConsole 1.6.0 → 1.7.0,
Wifi 1.5.0 → 1.6.0. LED, MQTT, NTP, OTA, Storage, System, SystemInfo and WebUI
are unchanged.

## [2.6.1] - 2026-09-23

> **A corrective release, and the reason is SEC-16.** With authentication on,
> `POST /api/ota/update` and `/api/ota/check` were gated by the per-boot CSRF
> token alone: telling a device to fetch and install firmware from a URL needed
> no password, while uploading the same bytes did. Every 2.6.0 device with
> `enableAuth` on has that hole. Four OTA read routes answered a stranger with
> the firmware URL, the running version and the update state in the same
> breath (SEC-17). All six now take the WebUI's `authorize()` gate, measured on
> a board: 0 of 2 routes refused before, 2 of 2 after.

> **This release adds public API and is numbered as a patch.** `2.6.1` says
> what it is for — the security fix above — rather than what it contains.
> `HomeAssistantComponent::getPendingPublishCount()` and
> `HAStatistics::statesRefused` are new, which under strict SemVer would make
> it a minor; the component versions do carry the minor (HomeAssistant 2.2.0 →
> 2.3.0, Core 1.9.0 → 1.10.0). Nothing is removed and nothing is renamed, so
> no consumer breaks either way. Pin an exact version if you need the
> guarantee.

> **2.6.0 told you to republish entity states from your own `mqtt/connected`
> handler. That advice is now unnecessary — and it was the symptom of a
> defect.** A state published while the broker was unreachable was skipped and
> nothing sent it afterwards, so Home Assistant kept showing the *retained*
> pre-outage value, with confidence, until the entity changed again. A door
> contact that opened during an outage read closed. The component now holds
> the payload and publishes it when the link returns (BUG-46). If you took the
> workaround, keep it or drop it: it publishes the same value twice, and the
> last one wins. `publishStateJson()` and `publishAttributes()` are covered on
> the same terms — every `HALight` lost its state to the same guard, and
> attributes used to reach MQTT's offline queue instead.

> **Publishing an event from a task other than the application loop is now
> supported on ESP32.** The EventBus said in its own header that it assumed one
> thread, and a WebUI settings write publishes a Storage event from the
> `async_tcp` task while `Core::loop()` drains the same queue from `loopTask` —
> an intermittent panic on core 0 (BUG-60). The bus now serialises the two with
> a recursive lock, handlers dispatched outside it: 1.88 million publishes in
> 89 s on a WROOM-32D, +1 336 B of flash, nothing on ESP8266. HomeAssistant's
> new state store takes the same lock, so `publishState()` is safe from a web
> handler.

### Added

- **`HomeAssistantComponent::getPendingPublishCount()`** — states and
  attributes a broker outage is holding. One slot per entity and topic, so it
  never exceeds twice the entity count; non-zero during an outage and for the
  first loops after a reconnection, which drains four per `loop()`.
- **`HAStatistics::statesRefused`** — payloads never held, because they were
  over the MQTT event field or over the store's 2 048-byte budget. The
  counterpart of `discoveryRefused`, which exists because a refusal nobody
  counts is a refusal nobody sees.

### Changed

- **`publishAttributes()` now takes the same connectivity policy as a state.**
  It had no guard at all, so an attributes document published during an outage
  went into MQTT's offline queue and arrived stale; it is now held and
  coalesced like a state. One policy where the component had two.
- **The three Home Assistant examples no longer gate an entity publish on
  `isMQTTConnected()`.** That pattern is what the store makes unnecessary, and
  it defeats it — the component never sees the value, so it cannot hold it.

### Fixed

- **OTA: a URL install needed no password** (SEC-16, HIGH). `/api/ota/update`
  and `/api/ota/check` took the CSRF token alone. Both now take `authorize()`,
  like the upload route beside them. Five native cases and a removal check;
  the WROOM-32D read 0 of 2 routes refused before the fix and 2 of 2 after.
- **OTA: the read routes served device state to an unauthenticated client**
  (SEC-17). `/api/ota/status` and `/api/ota/unified` answered `200` with the
  firmware URL, the running version and the update state to a client
  `/api/ui/token` refused in the same run. Reading `app.js` settled the
  question the finding had parked: nothing in the page fetches them.
- **Core: the EventBus was mutated from two tasks** (BUG-60, HIGH). See the
  note above. A probe that keeps only the two calls that meet turns an
  intermittent crash into a boot loop on demand; an application-level soak over
  303 settings writes had survived the unfixed firmware.
- **HomeAssistant: an entity state published during a broker outage was lost**
  (BUG-46). See the note above. Measured on a WROOM-32D against a broker
  stopped and started under it: six held payloads across all three publish
  paths, drained 6 → 2 → 0 at the reconnection and all six received by the
  broker; with the fix removed, nothing at all in 125 s.

### Internal

- The examples and the reference say in as many words not to gate a publish on
  the link, and the reference documents where the paced drain stops: above
  about thirty entities the reconnection's discovery burst alone overruns the
  event queue, with or without the store.
- Filed, not fixed: **BUG-61** — `HASwitch::state` and `HALight::state` are
  public and documented as the current state, but written only by
  `handleCommand()`, so they follow what Home Assistant commanded rather than
  what the device published. **CI-19** — HomeAssistant's `esp32dev` test
  environment declares a suite that calls a native-stub-only helper, so it has
  never built.

**Component versions**: Core 1.9.0 → 1.10.0, HomeAssistant 2.2.0 → 2.3.0,
OTA 1.9.0 → 1.9.1. The other nine do not move — Storage and System changed only
a test and an example respectively.

## [2.6.0] - 2026-09-21

> **Five WebUI settings fields now refuse values they used to accept and store,
> a sixth refusal names a field that does not exist, and two of them say so with
> a modal.** A settings POST that answered
> `{"success":true}` can now answer `{"success":false}`, so a client that drives
> `/api/ui/action` itself and reads the answer will see the difference. What
> changed, and why each one was wrong: the **MQTT port** took anything —
> `65536` wrapped through `uint16_t` and landed as `0`, a broker the device can
> never reach, stored as if it had saved; an **MQTT field the provider does not
> know** fell through to `setConfig()` with an unmodified copy and reported
> success, which also cost a needless flash write on every such request; the
> **NTP sync interval** was assigned only when positive but answered success
> either way, so the page reported a save that had not happened — and it now
> also refuses anything above the ceiling of the millisecond conversion
> `begin()` hands to the SNTP client; and **RemoteConsole's port and
> log level** read `"2424x"` as `2424`, because `String::toInt()` is `atol()`.
> **LED brightness** changes too, though a slider cannot reach it: a hand-made
> POST of `"abc"` used to darken the LED.
>
> A numeric settings field is now digits only, and what happens next is the
> field's own: a port, a log level and a sync interval out of range are refused,
> while a brightness that parses and overshoots is still clamped, as a slider
> should be. How those refusals reach the person typing is the note below.
>
> `getWebUIData()` also answers `"{}"` rather than `"null"` for a context a
> provider does not handle. `IWebUIProvider`'s default implementation always
> returned `"{}"`; what is new is that the contract is written down and six
> overrides now keep it.

> **Every WebUI refusal now names its reason, and the page shows it on the field
> instead of in a modal.** A settings POST that answered a bare
> `{"success":false}` now answers `{"success":false,"error":"<reason>"}`:
> twenty-six refusals across seven providers used to say nothing at all, and the
> two that did name theirs popped an `alert()` that held the page's own live
> updates until somebody dismissed it. A client driving `/api/ui/action` itself
> gains a reason it can read, and nothing that was accepted becomes refused by
> that change alone. Four providers already named some of their refusals — MQTT,
> NTP, Wifi and the WebUI's own settings — and those fourteen answers no longer
> raise a modal either.
>
> Four settings do change what they accept. **The NTP sync interval field is
> denominated in seconds** — 3600 to 4294967, where it was hours; a stored
> interval below an hour used to render as `0`, a value the field would then
> refuse to save. If you post that field from a script, send seconds.
> **An LED effect or LED name outside the list is refused**, where an unknown
> effect used to become `Solid` and an unknown name used to leave the selection
> where it was, both answering success. And **the telnet `level` command takes
> 0-5** — the range its own WebUI field and `/api/console/loglevels` already
> offered — and refuses what is not a number, where `level abc` set `0` and
> silenced the log.

> **A lost MQTT link is now announced, and HomeAssistant stops publishing during
> one.** `mqtt/disconnected` used to fire only for a deliberate `disconnect()`;
> it now fires whenever the link goes, which is what `mqtt/connected` has always
> done. That closes the asymmetry — and it changes HomeAssistant's behaviour,
> which is why this note is here. Its `mqttConnected` guards now stop the
> publishes they were written to stop, so **a state published while the broker is
> unreachable is skipped rather than queued**, and nothing republishes entity
> states when the link returns: `republishEntity()` republishes *discovery*, and
> `HAEntity` holds no state. Before this release those states went into MQTT's
> 100-message offline queue and arrived stale after the reconnection. **If your
> entities change rarely and you were relying on that, publish them again from
> your own `mqtt/connected` handler.** Tracked as BUG-46; the component-side
> remedy is a decision between a per-entity cost and an opt-in.

> **Every Home Assistant entity's availability topic changes, and it is the
> change that makes availability work.** The discovery documents advertised
> `{discoveryPrefix}/{nodeId}/availability`, which no Last Will ever wrote, so a
> device that dropped off stayed green in Home Assistant for ever — observed on a
> production broker with `<clientId>/status offline` and
> `homeassistant/<node>/availability online` retained side by side. `avty_t` is
> now the topic the broker corrects: by default `{clientId}/status`, and if you
> set `HAConfig::availabilityTopic` yourself the MQTT Last Will moves onto it
> instead. Home Assistant follows the new topic from the retained discovery
> document with no action; the stale retained `online` on the old topic is
> orphaned and worth clearing with an empty retained publish.

> **The EventBus queue is now bounded by the bytes it holds rather than by a
> count of 32 entries.** A burst of *small* events is no longer truncated at 32 —
> that is a visible behaviour change, and it is why this note is here. The worst
> case is unchanged: the budget is 32 events the size of an `MQTTPublishEvent`,
> which is what the old count stood for, so no device holds more than before.
> `QueueCost` is public, and `-DDOMOTICS_EVENTBUS_QUEUE_BYTES` lowers the budget
> where a board cannot carry it. The once-a-minute drop line now reads
> `EventBus dropped N events (queue budget B, peak P %)`.
>
> The cost model is calibrated per chip. The ESP8266, the xtensa ESP32 and the
> ESP32-C3 are measured; **the ESP32-S2 and -S3 take a conservative set**, since
> no board here has weighed one. Read the budget as a close estimate of the heap
> the queue holds and **not as a ceiling on it**: a full queue measures 2 to 3 %
> above what the model charges, on both boards it was weighed on.

### Added

- **A WiFi scan card in the WebUI settings** (BUG-47). `wifi_scan` carries a
  Scan button and the last scan's summary, and it is always interactive, so it
  needs no Edit and redraws while you watch it. The scan action existed and was
  handled, but it was a field of no context — no page could send it. A POST of
  `scan_networks` now answers `{"success":false,"error":"Scan already running"}`
  when one is in flight, where it always answered success.
- `ComponentConfig::digitsOnly(const String&)` is public: the digits-only rule
  the settings fields already used, now also the console's `level` command,
  rather than a fourth copy of the same loop.

### Changed

- **`WifiComponent::startScanAsync()` returns `bool`** — `false` when a scan is
  already running, where the second call was a silent no-op. Callers that ignore
  the return are unaffected.
- **`getLastScanSummary()` answers `No networks found` for a scan that completed
  with none**, where it left the previous summary text empty. An empty summary
  now means one thing only: no scan has run. A page that printed the empty
  string printed nothing; it now prints the sentence.

### Fixed

- **Wifi: a scan started while provisioning was never read back** (BUG-47).
  `WifiComponent::loop()` returned at its empty-SSID check forty-six lines
  before the scan poll, and AP provisioning is exactly the state with no SSID
  configured — so the summary stayed `Scanning...` for good and, the flag never
  clearing, every later scan was refused for the life of the component. The poll
  now runs before that return. On an ESP32 in AP mode the *first* scan of a
  process is still never delivered by the platform and reports `Scan failed`
  within six seconds; a second click works. Tracked as BUG-59. A scan still in
  flight is also released by `shutdown()`, which used to leave the SDK's result
  list allocated and the next scan refused.
- **WebUI: a refusal either shouted or said nothing** (BUG-51). `app.js` had one
  way to report one: `alert(data.error)`. So a provider chose between a blocking
  modal and silence, and seven of them chose silence — twenty-six bare refusals
  a user never saw, since a refused field only redraws from the stored value at
  the next tick, and outside edit mode only once it has lost focus. The reason
  is now written under the field it belongs to, on the card when no field is in
  cause, and cleared when the next attempt starts rather than by a redraw.
  Measured on a board each side of the fix, on both paths: the Edit/Save card and
  the one that posts on change.
- **Three surfaces still accepted a value, discarded it, and answered success**
  (BUG-52). The telnet `level` command read `abc` as `0` — logging off — and
  `3x` as `3`, and stopped at 4 where its own WebUI route and
  `/api/console/loglevels` go to 5. `LEDWebUI` turned any unknown effect name
  into `Solid`, and any unknown LED name into no change at all.
- **NTP: an interval below an hour could be stored, was shown as `0`, and could
  not be saved back** (BUG-53). The field is now denominated in seconds, so what
  the page shows is what the component holds.
- **WebUI: Cancel restored nothing** (BUG-54). It looked up each field by its
  bare name while fields render as `<contextId>_<name>`, so the baseline it
  saved on entering edit mode was always empty. What was typed stayed on screen
  until the next tick redrew it — and did not go at all while the field held
  focus. Nothing was ever stored; the display was the whole defect.
- **WebUI: the settings pages disagreed about what they refuse, and three of
  them stored values no device can use** (BUG-45). Found by writing the first
  native suites those providers had ever had: every divergence was visible by
  reading, and none had ever been read. MQTT took a port with no range check
  where RemoteConsole refused one; MQTT answered success for a field it did not
  know where NTP named it; NTP accepted a sync interval it then discarded; and
  six providers returned `"null"` where `IWebUIProvider`'s default returns
  `"{}"`, which `UpdateBuilder` skipped for `"{}"` but not for `"null"`. A
  settings field that holds a number is now parsed digits-only — the rule BUG-40
  set for `ComponentConfig` — and the range policy stays the field's: refused
  where a range exists, clamped where a slider clamps. `UpdateBuilder` skips
  `"null"` as well, so a provider that regresses cannot put `"ctx":null` in an
  SSE payload. `LEDWebUI::getWebUIData()` also gained the null-component guard
  the other eight providers already had; without it a provider built without its
  component segfaulted on the dashboard context rather than answering. Measured
  with a real browser on an ESP32: typing `65536` into the MQTT port stored `0`
  with nothing said, and now leaves `1883` standing and says `Invalid port`; an
  NTP interval of `0` stored nothing and said nothing, and now says
  `Invalid sync interval`. See the note at the top of this section for what a
  named refusal looks like to the person typing.
- **NTP: a sync interval above ~49.7 days made the client resync several times
  a second** (BUG-45's lot). `begin()` converts the interval to milliseconds in
  a `uint32_t`, and nothing clamped it: `4294968` seconds wrapped to **704 ms**
  and 1194 hours to 57 minutes. The settings page now refuses anything above 1193 hours, but
  `setConfig()` and the persistence restore never pass through it — the
  conversion itself now holds the value at the ceiling. A device carrying such
  an interval in storage stops hammering its NTP servers after this release.

- **MQTT: a link the broker or the network dropped was never announced, so
  `HomeAssistant::isReady()` answered true over a dead link** (BUG-44).
  `mqtt/disconnected` had exactly one emission site, inside `disconnect()`, and a
  dropped link never reaches it — `loop()` went straight to reconnection, and
  `disconnect()` would have refused anyway on its own `if (!isConnected())`
  guard. `mqtt/connected`, meanwhile, fired on every reconnection: the pair was
  asymmetric and only half of it was observable. **If you have been subscribing
  to `mqtt/connected` alone because its opposite never came, you can now pair
  them.** The event is emitted where the loss is noticed, at `loop()`'s
  transition out of the connected state and before any reconnection can announce
  its own success; a new `[MQTT] Connection lost` warning marks it in the log,
  and `getState()` stops reporting `Connected` over a dead link. Measured on a
  bench ESP32 with the broker restarted under it: the same capture held two
  `mqtt/connected` and no `mqtt/disconnected` before, one of each after, and
  HomeAssistant's `isReady()` went from `true` for the whole outage to `false`
  for its duration. The `mqttConnected` guards inside `publishState()` and
  `publishStateJson()` guard again — see the note at the top of this section for
  what that changes for entity states during an outage. `publishDiscovery()` and
  `republishEntity()` are *not* guarded: their `mqttConnected` checks sit at the
  call sites inside `addSensor()` and friends, so calling either directly during
  an outage still queues. Clearing the broker at runtime is covered by the same
  transition: it used to leave the component reading `Connected` for ever.
- **HomeAssistant: the availability topic had no Last Will, so no device ever
  went unavailable** (BUG-43). Home Assistant watches exactly one topic per
  device, the one `avty_t` names, and only the broker can write `offline` to it
  after a device drops off. The component advertised its own retained topic and
  the Last Will sat on another, so the two contradicted each other indefinitely —
  on an alarm panel, the difference between a fault and a silent fault. The two
  are now one topic, and symmetric: whichever of `HAConfig::availabilityTopic`
  and `MQTTConfig::lwtTopic` the application names moves the other, at boot and
  through `setConfig()` afterwards, and a session already open is reopened so the
  broker holds the new will rather than the old one for the rest of its life.
  Three configurations cannot be reconciled and are now named in the log instead
  of being advertised as if they worked: no Last Will at all, a Last Will with no
  topic, and a will payload other than `offline` — Home Assistant is told
  `pl_not_avail: "offline"`, so a will that says anything else lands on the right
  topic and still never marks the device unavailable. On the alarm panel the
  discovery document also loses fourteen characters per entity against the size
  ceiling BUG-38 measured; a short `nodeId` with a MAC-derived `clientId` can go
  the other way. `MQTTConfig::lwtRetain` is **forced to `true`** when a
  HomeAssistant component is present: availability is published retained, and a
  transient Last Will would leave that retained `online` standing after the
  device is gone.
- **ESP8266: `Core::begin()` took a quarter of the 4 KB cont stack and could
  panic an application at its next `yield()`** (BUG-42). The 1 KB buffer that
  formats a promoted flight record was a local of `begin()`, so the compiler
  reserved it in the prologue whether or not a record existed, and it was still
  held while every component's `begin()` ran on top of it. Measured on a
  nodemcuv2: the Storage board suite reached its sixth test with **32 bytes** of
  cont stack left and died on a bare `yield()` — `Panic
  core_esp8266_main.cpp:191`. The block moved to a function of its own, which
  returns before the components are initialised: `Core::begin()`'s frame goes
  from 1 216 to 208 bytes and the same suite ends with 896 bytes to spare. No
  output, API or behaviour changes. **If you ship on an ESP8266 and have seen
  unexplained `__yield` panics at boot, this is a candidate.**
- **EventBus: the queue counted entries, and a boot lost eight events** (BUG-41).
  Nothing drains the bus between the first component `begin()` and the first
  `Core::loop()`, and a FullStack application emits about forty events in that
  window against a cap of 32. Measured on a bench ESP32: eight dropped at every
  boot — `wifi/ap/enabled`, `network/ready`, `storage/ready` and five
  `component/ready`. They were harmless by an accident of ordering, and ten more
  emissions would have unsubscribed a device from its own MQTT commands in
  silence. The bound is now `QueueCost::kBudgetBytes`; the boot burst costs about
  6 KB of it and loses nothing — measured on a board, before and after: eight
  dropped in AP mode and six in STA, zero in both after. The fix is also 1 844
  bytes smaller in flash than the entry cap it replaces. This does **not** fix the
  MQTT connect burst,
  which is made of full-size events — its cliff moved by exactly one entity (29
  sensors to 30) and shrinking it is LO-2's work.

### Added

- **Two helpers for provider authors**, free `inline` functions in
  `IWebUIProvider.h`: `webUIContextData(doc)` serialises a context document and
  answers `"{}"` for one no branch touched, and `webUIParseUnsigned(value, out)`
  reads a settings field as an unsigned number, digits only, refusing a numeric
  prefix and anything wider than `uint32_t`. Both are documented in the WebUI
  technical reference; neither is virtual, so no provider has to change.

- `EventBus::getQueuedBytes()` and `getQueueHighWaterPct()`, and
  `-DDOMOTICS_EVENTBUS_QUEUE_BYTES` to lower the budget on a board that cannot
  carry 32 reference events.

### Internal

- **The OTA upload endpoint's security gates now run under test** (TEST-8). No
  public API changes. Every OTA test used to call `beginUpload()` and its
  neighbours directly, one layer below the handler that a browser actually
  reaches, so the CSRF check, the credentials check and the state reset that
  must precede it, the abort on a vanished client, the widened receive-idle
  limit and the narrowing of the announced upload size had never been executed
  by anything automated. `OTAWebUI.h` could not compile on the host at all —
  it reaches `<ESPAsyncWebServer.h>` — so the suite was impossible rather than
  missing. Mocks carrying the real library file names now live in
  `tests/mocks/libraries/` and only OTA's native environment sees them; the
  real `WebUIComponent` registers its routes on the host and the suite drives
  them. Ten cases, nine removal checks, and the native total moves 1 096 →
  1 107. A dead `tests/mocks/MockAsyncWebServer.h`, advertised by three
  documents and included by none, was deleted with them.

- **The four WebUI provider settings pages now have native suites** (TEST-9).
  No public API changes and no production header changed. `MQTTWebUI`,
  `NTPWebUI`, `OTAWebUI` and `RemoteConsoleWebUI` could not be compiled by any
  native test, because each reaches `<ESPAsyncWebServer.h>` through `WebUI.h` —
  so the pages that write a broker address, a port, an NTP server list, a
  timezone and a log level into a device's configuration had never been
  exercised at all. TEST-8's library mocks resolve the include, and three suites
  add 41 cases over the two registered routes, the range checks, the
  comma-separated server parsing, the hours-to-seconds conversion, the boolean
  coercion and the change detector that gates every SSE push. Reading what those
  pages accept filed **BUG-45**: four divergences between providers doing the
  same job, each pinned by a test rather than fixed here. Native total 1 107 →
  1 151.

## [2.5.0] - 2026-09-16

> **This release adds two public fields, refuses one configuration it used
> to accept, and changes what the native test stub does with a non-number.
> It ships as a minor release**, the departure 2.1.0 through 2.4.0 took,
> recorded here for the same reason.
>
> **Authentication with an empty password is refused** on the WebUI and the
> console. A device that stored `enable_auth=true` with no password boots
> with authentication *off* and a warning — it was never protecting
> anything, `admin` with an empty password got in — and the next settings
> save persists the cleared flag. `SystemConfig::consolePassword` is new;
> without it a System user could not turn console authentication on at
> all. `RemoteConsoleConfig::authDelayMaxMs` (8 s; `0` disables) caps the
> wait a failed `auth` line sets before the next attempt from that address
> is read; nothing is ever blocked or disconnected for failing.
>
> **Downstream native suites**: the `String` stub's `toInt()`/`toFloat()`
> return `0` on a non-number instead of throwing, saturate to the boards'
> 32-bit range, and `String(float)` prints two decimals as both cores do. A
> test that relied on the throw sees the change; one that compared six
> decimals sees two.
>
> **Local checkouts**: every manifest in this repository depends on its
> siblings through `symlink://`, and `embed_webui.py` finds its sources
> behind one. A project that depends on a checkout should say
> `symlink://../DomoticsCore` rather than `file://` — the latter copies the
> whole repository into `.pio/libdeps` and never refreshes it. Nothing
> changes for a project that installs from the registry.

### Security

- fix(remoteconsole): a failed `auth` line sets a wait — 1 s, doubling per
  consecutive failure, capped by `authDelayMaxMs` (8 s; `0` disables) — before
  the next attempt from that address is read. Delay only: nothing is blocked
  and nothing is disconnected for failing; one success or a minute of quiet
  clears it (SEC-4).
- fix(webui): the `Access-Control-Allow-Origin: *` header is withheld while
  authentication is enabled (SEC-6).
- fix(webui, remoteconsole): authentication can no longer be enabled with an
  empty password — the settings card refuses it, a stored configuration with
  an empty password boots with auth disabled and a warning, and an empty
  `auth` line never authenticates. `SystemConfig::consolePassword` is new, so
  a System user can turn console authentication on at all (SEC-14).

### Fixed

- fix(core): `ComponentConfig`'s numeric validators take digits only — `"4x"`
  is no longer accepted as 4, `"1.5"` is no longer refused — and a parameter
  defined twice replaces the first definition instead of being validated
  twice (BUG-40).

### Testing

- The native `String` stub parses with `strtol`/`strtof` (`0` on garbage, a
  `long` saturated to the boards' 32-bit range) and prints two decimals, as
  both Arduino cores do. It ships in the Core package and every downstream
  native suite compiles against it; a suite that relied on `toInt()`
  throwing on a non-number sees the change.

### Development

- Every `file://../DomoticsCore-X` dependency in the repository's manifests
  is `symlink://` (PlatformIO 6.1.19 or later): the component is compiled
  where it lives, so nothing is copied into `.pio/libdeps`, nothing goes
  stale and `rm -rf .pio` is no longer part of a trusted run. The READMEs
  that handed a `file://` recipe say so, `clean_examples.py` is gone, and
  `embed_webui.py` finds `webui_src` behind a symlinked dependency — a
  project on `symlink://../DomoticsCore` builds (CI-15).

## [2.4.0] - 2026-09-14

> **This release turns two behaviours on by default, adds one strong symbol,
> renames what three Storage keys held, and changes the bytes every Home
> Assistant discovery document carries. It ships as a minor release**, the
> departure 2.1.0, 2.2.0 and 2.3.0 took, recorded here for the same reason.
>
> **A device with MQTT now publishes `{clientId}/telemetry` once a minute and
> `{clientId}/crash` retained at every connect** —
> `SystemConfig::telemetryIntervalSec` (60; `0` turns it off) and
> `telemetryHeapFloor`. With the HomeAssistant component present, eight
> `diagnostic` sensors are discovered per device, reading those two topics
> through a value template; three of them carry the ids FullStack used to
> declare by hand (`free_heap`, `uptime`, `wifi_signal`), so an upgraded
> device keeps its history rather than growing three frozen entities. An id
> the application declares first is left to it. The retained crash topic
> outlives a decommissioned device until someone clears it
> (`tools/on-device/mqtt_watch.py --clear`). The EventBus's 32-entry cap
> leaves **13 entities** to an application at connect. A sketch driving
> `Core` without `System` gets none of this.
>
> **Every Home Assistant discovery document is now written with Home
> Assistant's documented short keys** — `uniq_id`, `stat_t`, `cmd_t`, `dev`
> with `ids`/`mf`/`mdl`/`sw`, `pl_avail`, `cod_arm_req`, `sup_feat`, … Home
> Assistant reads both spellings and expands the short ones on receipt, so
> nothing migrates: a retained long-key config is replaced at the next
> connect. Anything *else* that parsed these documents by key must read the
> short names. The reason is below (BUG-38): the alarm control panel's
> document had been cut at 699 characters and published anyway for months.
> A document that still does not fit is refused, with a warning naming the
> topic and the size, counted in `HAStatistics::discoveryRefused`, never
> announced as queued.
>
> **`/api/system/info` and the SSE stream require credentials when
> `enableAuth` is on** (SEC-13), and `/` follows a runtime `enable_auth`
> change like every other route. A dashboard that read the info route or the
> stream without credentials on a device with auth enabled now gets `401`.
> **Two routes are new**: `GET /api/system/coredump` and
> `POST /api/system/coredump/erase` (OBS-1).
>
> **`OTAConfig::uploadIdleTimeoutSec` is new and defaults to 30 s**, replacing
> the 3 s receive-idle limit ESPAsyncWebServer applied to an upload's body
> (BUG-37). A client that vanishes mid-upload is dropped after 30 s of
> silence instead of 3; `0` disables the limit and restores the lock BUG-35
> removed.
>
> **`DOMOTICS_CRASH_HOOKS`** (default `1` for every build, bare `Core`
> included — this entry first said "set by `System`, off for bare-`Core`
> users", which the header never did; corrected 2026-09-15) defines a **strong `custom_crash_callback`** on ESP8266 and takes the
> ESP32 failed-allocation hook; a sketch that defined its own
> `custom_crash_callback` gets a link error until it passes
> `-DDOMOTICS_CRASH_HOOKS=0` or chains through the user hook the recorder
> forwards to. The three Storage keys `BootDiagnostics` persisted are
> replaced by one `bootdiag` blob, migrated on the first boot; the `bootdiag`
> console text changes shape; the forced-crash console commands (`crash
> abort|oom|null|swdt|hwdt|hang`) exist only under
> `DOMOTICS_ENABLE_CRASH_COMMANDS`, on in the test environments and off in
> every shipped default. The flight record moved to layout 2, migrated once
> with the previous death intact. On ESP8266 the core's own postmortem line
> `last failed alloc call` now means "since the last sample", not "since
> boot". QoS is 0 everywhere the roadmap had said 1: the client sends nothing
> else.

### Security

**SEC-13 — WebUI: `/api/system/info` and the SSE stream ignored `enableAuth`.**
The info route had no gate; the stream had none either. Both read `200` to
nobody with auth on, measured on a WROOM-32D. The info route takes the idiom
its nine siblings use; the stream takes a middleware that calls the WebUI's
gate live — not `setAuthentication()`, which copies the credentials at
`begin()` and misses a password changed at runtime, and not `setFilter()`,
which turns a refusal into a `404` the browser never re-prompts on. The
gate is now public as `WebUIComponent::authorize()`, and OTAWebUI's three
inlined copies call it. Found on the way: `/` was gated on a copy of
`enableAuth` taken at construction. After: `401` without credentials, `200`
with, the stream flowing events, in `curl` and in Chromium.

### Observability

The series that 2.3.0 opened closes here. Every item filed on 2026-09-05 is
done; nothing in Observability remains open.

- **A flight recorder in RTC memory (OBS-3, Lot B)**: an 83-word record —
  heap trend, phase marker, last loop timestamp, the crash callback's
  registers — survives every death class on both platforms, and reaches the
  next boot's `bootdiag` before anything else runs. The record stays in RTC
  until persisted, so a device that dies again during bring-up still gets
  it out on the boot that connects. The phase marker and the failed-
  allocation group sit outside the CRC, self-validated, because the boards
  showed every promoted record torn when they were inside it. Cost on a
  nodemcuv2 idle loop: 46 µs with the tick against 39 without, on one
  build — another build of the same source read 81–82 with it on, so the
  figure belongs to the link layout, not to the recorder.
- **The out-of-memory moment (OBS-4, Lot C)**: on ESP32 the platform's
  failed-allocation hook stores count, size, free/largest and the caller's
  caps straight to RTC from whichever task failed; on ESP8266 the sampler
  takes the core's two globals into the record and clears them. Measured: a
  healthy FullStack on a WROOM-32D never fires; squeezed to 12 KB it died
  of the task watchdog after 168 survived failures, the count saying how
  far down it was. `Core::loop()` logs the count at most once a minute.
- **What leaves the device (OBS-5, Lot D)**: the telemetry and crash topics
  above, published through the new `MQTTComponent::publishNow()` from a
  stack buffer. Measured on the WROOM-32D: 144–161 bytes per tick, the
  crash record retained at connect, every minute for 21 minutes at 13 KB
  allocatable; 142 bytes on the nodemcuv2. A Home Assistant container on
  the bench, onboarded through its REST API, discovered the eleven FullStack
  entities and kept them across the BUG-38 change of keys.
- **The core dump off the device (OBS-1, Lot D)**: `GET /api/system/coredump`
  streams the image the ESP32 core wrote at the last panic as a fixed-length
  response with a `Content-Disposition` naming the build id;
  `POST /api/system/coredump/erase` checks the CSRF token first, then auth,
  refuses `409` while a download is in flight, and refreshes the boot
  diagnostics so `bootdiag` stops announcing the dump. Measured: a null
  dereference from the console handler, 18 052 bytes downloaded and decoded
  against the build's ELF to the crashing line, erased in 0.05 s.

### Fixed

- **BUG-38 — HomeAssistant: the alarm control panel's discovery document was
  longer than the event field, and was published cut.** 774 characters with
  the default device block against a 699-character `MQTTPublishEvent`
  field; the panel suite had passed for months because ArduinoJson yields
  the keys parsed before the cut and the test asserted only those, and Home
  Assistant discards a document that does not parse. The keys are
  abbreviated (see the top): the tested panel is 638 characters. The
  alternative, a 1024-byte field, was refuted on ESP8266 by a second gate —
  PubSubClient's 768-byte packet buffer, which the 774-byte panel already
  exceeded — and would have grown every EventBus copy by 324 bytes on both
  platforms. A panel with six arm modes, a 32-character node id, a
  configuration URL and an area is 974 characters and stays refused, aloud.
- **BUG-39 — MQTT: a queued message larger than the client buffer stalled
  the queue for good.** The queue retried a message PubSubClient refused for
  size on every `loop()` and never dropped it, so everything behind it
  waited forever, with one `ERROR` line naming no topic — reachable since
  BUG-29 sends the eleventh and later publishes of a connect burst through
  that queue. One `packetFits()` (`topic + payload + 7` against
  `getBufferSize()`) is now shared by `publish()`, `publishNow()` and the
  queue; it names the topic, counts a `publishErrors`, and the queue drops
  what never fits. `publishNow()` had been counting `+5` where the client
  tests `+7`.
- **BUG-37 — OTA: an HTTP firmware upload died with a broken pipe whenever
  the link was quiet for 3 s.** ESPAsyncWebServer arms a 3 s receive-idle
  timeout on every client and clears it only when a response starts, so it
  ran for the whole body of an upload — and an ordinary WiFi link is quiet
  for longer than that in TCP retransmission backoff. `uploadIdleTimeoutSec`
  (30 s) replaces it once the first body chunk has passed the gates. Proven
  with a drained-silence probe on both boards, 3 of 3 natural uploads and
  one full commit on the WROOM-32D.
- **BUG-36 — Core: `EventBus::enqueue` never decremented `pendingByTopic`
  for the event it dropped on overflow.** Fixed with the recorder's lot; the
  per-bus drop counter it needed is in the flight record and in
  `getDroppedCount()`.
- **DC-16 — `/api/ntp/timezones` was registered twice** by a FullStack
  build: once by `NTPWebUI::init()`, which nothing in System called, and
  once by System's own copy of the handler. One registration, by the
  provider.

### Changed

- **MQTT**: `publishNow(topic, payload, len, retain)` — no queue, no
  `String`; offline, over the rate limit or over the client buffer it
  returns `false` and the sample is gone. A size refusal in `publish()` now
  says which topic.
- **HomeAssistant**: `HAEntity` gains `entityCategory`, `valueTemplate`,
  `jsonAttributesTopic`, `stateTopicOverride` and `useAvailability`, emitted
  only when set and honoured by `publishState()`/`publishAttributes()`;
  `entity(id)`; a duplicate id warns at registration (Home Assistant keeps
  the first config); an `entity_category` Home Assistant does not accept is
  left out and warned; `HAStatistics::discoveryRefused`, on the WebUI detail
  card.
- **WebUI**: `authorize(request)` is public.
- **System**: `telemetryIntervalSec`, `telemetryHeapFloor`; the recorder is
  promoted first in `System::begin()` and held until persisted; the boot-
  diagnostics formatter left `System.h` (ARCH-1's residue, restated on the
  number — `begin()` is 79 lines).
- **Core**: `FlightRecorder`, the crash and restart hooks, the HAL seams
  `coreDumpRead()`/`coreDumpErase()` and the allocatable heap gauges — on
  ESP32 `getFreeHeap()` counts IRAM that `malloc` cannot hand out: 116 068 B
  allocatable against the 165 292 B the old sensor reported.

### Testing

- **Native**: 972 test cases across 13 projects, up from 844 at v2.3.0 —
  both figures read from the CI runs at the tags rather than projected (the
  2.3.0 entry said 851; that was a projection). The System native suite
  proves every telemetry rule with a scripted sink, since it compiles
  without MQTT and HA by design; the HA suite pins the exact bytes of a
  discovery document before and after the lot; the MQTT suite pins
  `publishNow()`'s three refusals and the queue drop, each with a mutation
  that turns it red.
- **On hardware**: three campaigns on the WROOM-32D and the nodemcuv2, and
  a Home Assistant container for Lot D.
  Every board finding that the native suites had missed is recorded in the
  roadmap with the fix it caused — the torn RTC record, the elided `new`
  chain, the SSE stream unreachable without `Accept: text/event-stream`,
  the alarm panel's cut document.
- **Tooling**: `tools/on-device/` gains the flight-recorder probe with MQTT,
  `crash_check.sh`, `mqtt_watch.py`, `webui_auth_check.py` and
  `coredump_check.py`. Working documents — specs, plans, reviews, handoffs
  — now stay out of the tree; `docs/deferred-work.md` and `docs/decisions/`
  are what survives a lot.

## [2.3.0] - 2026-09-05

> **This release changes two public contracts and ships as a minor release.**
> The same departure 2.1.0 and 2.2.0 took, recorded here for the same reason.
>
> **`/api/ui/action` is `POST`, and every state-changing HTTP route now
> requires a per-boot CSRF token** (`X-DC-Token` header or `token` query,
> fetched from `GET /api/ui/token`). The device's own page does this for you.
> Anything else that drove the API — a script, a dashboard, `curl` — gets a
> `404` on the old `GET` shape and a `403` without the token. That is SEC-10,
> below, and it is the point: those requests were reachable cross-origin from
> any page you visited.
>
> **`EventBus::publish(topic, value)` refuses at compile time any payload
> type that is not trivially copyable.** `emit<String>(…)` no longer builds.
> It never worked: the queue byte-copied the `String` and dispatched it after
> the publisher's local had gone, so a subscriber doing
> `static_cast<const String*>(payload)` read freed heap. Publish bytes instead
> — `publish(topic, ptr, size)` — and read them as bytes. The one shipped
> payload this touches is Storage's `EVENT_READY`, which now carries the
> namespace as a C string rather than a `String` object.
>
> **On ESP32 and ESP32-C3, `System` now arms a loop watchdog by default** —
> 30 s, `SystemConfig::loopWatchdogSeconds`, `0` to disable. A sketch that
> calls `System::loop()` at least every 30 s never notices. One that stops
> calling it for that long is now a panic and a core dump instead of a silent
> hang — which is the point: measured on a WROOM-32D and a C3, a stuck
> `loop()` never rebooted, because the Arduino core keeps `loopTask` off the
> task watchdog (OBS-7). It arms the task that calls `System::loop()` and
> **reconfigures the task watchdog timeout globally**: on ESP32 the idle
> task's 5 s becomes the same 30 s. It is written against the IDF 4.x API
> the 2.0.x core ships; on an IDF 5 core it compiles with a warning and
> arms nothing, and the boot log says so. And `BootDiagnostics` renamed its heap fields —
> `lastBootHeap`/`lastBootMinHeap` are `bootHeap`/`bootMinHeap`, a loud
> compile-time break for the rare code that read them — because they
> described the new boot under the previous run's name. The persisted keys
> follow (`boot_heap`, `boot_minheap`) and the old ones are removed on the
> first boot (OBS-6).

### Security

**SEC-10 — WebUI: an unauthenticated cross-origin request could install
firmware.** Every state-changing WebUI route accepted a request that did not
come from the device's own page: the action dispatcher was registered as
`GET` and synthesised `"POST"` for the provider guards, and `/api/ota/upload`
accepted a bare `multipart/form-data` body — CORS-safelisted, no preflight.
Measured on a `nodemcuv2`: a cross-origin `fetch(…, {mode:'no-cors'})`
installed arbitrary firmware and rebooted the device. `enableAuth` would not
have closed it, because browsers attach cached Basic credentials to
cross-origin requests.

The fix is the per-boot token described above, minted from the hardware RNG
(`esp_random` / `os_get_random`, never Arduino `random()`), served by a route
that carries no CORS headers so cross-origin script cannot read it, and
checked independently of `enableAuth` on `/api/ui/action`, `/api/ota/upload`
(before flash is erased), `/api/ota/check`, `/api/ota/update`'s action branch
and `/api/components/enable`. Verified on the board in both directions.

**SEC-11 — OTA: `/api/ota/update` and `/api/ota/check` had no authentication
at all**, even with `enableAuth` on. Gated by the same token.

**SEC-8 — OTA: `maxDownloadSize` bounded downloads and not uploads.** It now
bounds both; an upload that announces more than the limit is refused before
the first byte reaches flash.

**SEC-9 — OTA: the upload path sized itself from the multipart envelope.**
The numbers the OTA subsystem reports now say what they measured. The fix
this finding first recommended — passing `0` for the size — was measured to
be a regression on both cores and was not applied; the roadmap entry opens
with a warning against its own former advice.

### Observability

The first lot of a new series: devices in the field reboot on their own and
nothing records why. This release reads what the platform already kept.

- **ESP8266 (OBS-2)**: the exception cause and program counter the SDK
  preserves across an exception or a watchdog reset now reach the boot log
  (`Reset detail: Fatal exception:28 … epc1:0x40217580`), `BootDiagnostics`
  and the `bootdiag` console command, with the `addr2line` hint. Measured:
  a hung loop reports `Software Watchdog` with `epc1` inside the loop. What
  it cannot see is said at boot on that platform: an `abort()`, an `assert`
  and an out-of-memory `new` all arrive as "Software/System restart", with
  nothing in the registers — indistinguishable from `ESP.restart()` by
  reason alone.
- **ESP32 / ESP32-C3 (OBS-1)**: the core writes an ELF core dump to the
  `coredump` partition on every panic, and nothing read it. The boot log now
  says whether the partition exists and whether a dump is waiting, with its
  size (`⚠ A core dump from a previous panic is waiting: 15268 bytes`);
  `bootdiag` names it. Reading it off the device comes in a later lot.
- **All platforms (OBS-7, OBS-6)**: the loop watchdog and the renamed boot
  heap fields, described at the top. On ESP8266 the watchdog call is a no-op
  — the SDK's soft WDT already resets a hang in about 3 s.

### Fixed

- **OTA (BUG-35): a client disconnect mid-upload locked OTA out until a
  power cycle.** The upload stayed "in progress" forever and every later
  attempt was refused. Reproduced with a scripted disconnect on both boards,
  red then green.
- **OTA (BUG-21): `ota/start` and `ota/end` were never emitted.** Both fire
  now, on every path.
- **OTA: the download path reported the size the server announced**, not
  the size it received, in both directions.
- **Core (BUG-30): `String` payloads on the EventBus were a use-after-free.**
  See the note above. The compile-time guard found ten publishing sites, seven
  of them in `Wifi.h` publishing a temporary; a grep had found seven.
- **HomeAssistant (BUG-31): the settings handler read six parameters nothing
  sends, and wrote flash on every request.** It now reads the field/value
  convention the dispatcher actually uses, and persists only on change.
- **WebUI (BUG-32): the device name was interpolated raw into every update.**
  A name containing a quote broke the JSON for every client, persistently,
  until renamed. Escaped at the sink; `SystemInfoWebUI` validates the input.
- **WebUI (BUG-34): `/api/ui/schema` truncated when the serializer could not
  make progress** — the fix its twin route received in v1.5.0 had never
  reached it. Both routes share one helper now, and the tests found the stall
  fires at ordinary chunk sizes.
- **WebUI (BUG-33): the streaming escaper's control-character test depended
  on `char` signedness.** Host-only in practice; measured against all three
  toolchains.

### Changed

- **Core**: `HAL::Platform::getRandomBytes()` — the hardware RNG, exposed for
  the token above and for anyone else who needs random bytes that are not
  `random()`.
- **WebUI**: `WebUI.h` (1008 → 769 lines) and `StreamingContextSerializer.h`
  (933 → 756) were split under the 800-line ceiling. New headers under
  `include/DomoticsCore/WebUI/` — `JsonStreamWriter.h`, `SchemaMemProbe.h`,
  `UpdateBuilder.h`, `SystemHeader.h` — and the schema chunk loop, which
  existed three times, lives once in `ProviderRegistry.h`. `#include
  <DomoticsCore/WebUI.h>` is unchanged.
- **Performance (MEM-2)**: `String` concatenation removed from the hot paths
  — HomeAssistant parses inbound MQTT without the allocator, WiFi builds its
  scan summary without growing a `String`, the console's help text is static.
  The 14-character small-string threshold the finding was reasoned against is
  10 on the ESP8266; the roadmap says so.

### Testing

- **Native**: 851 test cases across 13 projects, up from 715 at
  v2.2.0 — 819 before the observability lot, which added 32 across
  SystemInfo and System, driven through new `Platform_Stub.h` seams for the
  reset detail, the core dump status and the loop watchdog. TEST-4 gave WiFi a 16-case behavioural suite over the fallback
  ladder, AP mode and reconnection, on scriptable `millis`/heap/restart and a
  stateful WiFi stub; TEST-6 covered the WebUI-related providers; SIZE-1 and
  SIZE-2 made the chunk loop and the update builder testable for the first
  time.
- **On hardware**: a real `multipart/form-data` POST now runs against both
  boards, refused and accepted, each with a removal check that discriminates
  (TEST-8). Eight on-device suites compile in CI; seven ESP8266 and one
  ESP32-CAM have been executed on silicon. A second real-conditions campaign
  ran both boards against a real network, broker and browser and found BUG-35.
  **The ESP32-C3, which CI had compiled for since v2.1.1 and nothing had ever
  run on, ran the observability lot's probe on 2026-09-05**: same findings as
  the ESP32, with one difference — its Arduino core watches no idle task at
  all, so a hang is silent there for a different reason.
- **Tooling**: `tools/on-device/` — the harness the campaigns ran on, which
  reads the ESP32-CAM that `pio test` cannot; `clean_examples.py` learned the
  `test/` projects after a 19 GB recursion (CI-13).

## [2.2.0] - 2026-08-26

> **This release removes one public symbol and changes the behaviour of another,
> and ships as a minor release.** The same departure 2.1.0 took, recorded here
> for the same reason.
>
> `WebUIComponent::configure()` is gone. Like seven of the eight symbols 2.1.0
> removed, no code path read it — the break is at compile time and it is loud.
>
> The one worth reading twice does not break compilation at all.
> `MQTTComponent::publish()` **no longer returns `false` when the rate limit is
> reached**; it queues the message and returns `true`. Code that inspected that
> return to detect a dropped publish still compiles, still runs, and now never
> sees a drop — because there are no longer any. That is the correct behaviour,
> and it is why BUG-29 existed, but a caller counting rejections will silently
> count zero.
>
> `publishRateLimit` also no longer applies while disconnected. Offline,
> `maxQueueSize` is the bound; the limit governs what goes on the wire.

### Security

**SEC-2 — OTA: a firmware whose SHA-256 did not match was left bootable.**

The fix recorded as resolved in v2.0.1 did nothing, on either platform, for two
releases. It called `abort()` *after* `HAL::OTAUpdate::end(true)`, and `end()` is
the commit: on ESP32 it has already called `esp_ota_set_boot_partition()`, on
ESP8266 it has already staged an eboot copy over the running sketch. Neither
Arduino core lets an application undo that. The component reported `State::Error`
and skipped its own reboot, so nothing looked wrong — until any watchdog reset or
power cycle.

Verification now happens **before** the commit, so a rejected image is never made
bootable. Reproduced on hardware both ways: on a `nodemcuv2` and on an ESP32-CAM,
the pre-fix code really does arm the bootloader with a mismatched image.

**SEC-7 — OTA: the upload path had no integrity check at all.**

`finalizeUpload()` committed whatever arrived. SEC-3 authenticated the endpoint,
which stops a stranger pushing firmware, but did nothing about a corrupt transfer
from a legitimate one.

`beginUpload()` now takes an optional expected SHA-256 — supplied as an
`X-Firmware-SHA256` header or a `?sha256=` query parameter — and verifies it
before the commit. Set `OTAConfig::requireUploadHash` to refuse uploads that
carry none; note that this also rejects the built-in browser upload form, which
cannot send one.

### Fixed

- **MQTT (BUG-29): the publish rate limit silently discarded discovery.** A
  device declaring 9 sensors and 3 buttons left 9 sensor configs retained on the
  broker and none of the buttons. Rate-limited messages are now deferred into the
  queue that already existed and drained over the following seconds. The failure
  was order-dependent and silent: adding one sensor could remove an unrelated
  button.
- **LED (BUG-19): LEDs added after `begin()` were never driven.**
- **OTA**: the ESP8266 HAL's `abort()` no longer commits the update it was asked
  to discard once every announced byte has been written.

### Changed

- `WebUIComponent::configure()` removed — see the note above.
- `HomeAssistantComponent` no longer logs `Discovery published`. It emits on the
  EventBus and never learns the outcome, so it now says what it actually did.

### Testing

- The four ESP8266 on-device suites, unrunnable for months, were repaired and run
  on hardware for the first time. OTA adds a fifth, and an ESP32 suite a sixth.
- **715 native test cases** across 13 projects, up from 567 at v2.1.0.
- STOR-ESP-1 was withdrawn: the suite measured an undrained EventBus and charged
  it to Storage.

## [2.1.1] - 2026-08-23

### Fixed

**The library could not be installed for ESP8266, and had not been able to for
some time.**

`library.json` declared `ESP32Async/AsyncTCP` as a plain dependency. That package
is ESP32-only, so installing DomoticsCore from the registry or from GitHub for an
`espressif8266` target pulled it in and stopped at:

```
AsyncTCP.h:22:10: fatal error: sdkconfig.h: No such file or directory
```

`sdkconfig.h` is an ESP-IDF header; it does not exist on ESP8266. The manifest
listed `espressif8266` among the library's platforms throughout.

Nothing in this repository was affected. Every example lists components as
`file://` paths and names its own TCP backend, so the manifest was never
consulted here — the one path nobody in the project takes is the one every user
takes. If you build from the examples, or pin components individually, nothing
changes for you.

- fix(manifest): remove the unconditional `AsyncTCP` dependency (CI-8) [HIGH].
  `ESPAsyncWebServer` already declares the TCP backends conditionally and
  correctly — `AsyncTCP` for `espressif32`/`libretiny`, `ESPAsyncTCP` for
  `espressif8266`, `RPAsyncTCP` for `raspberrypi` — so the root entry was
  redundant on ESP32 and harmful on ESP8266. The transitive dependency now
  resolves the right backend per platform.
- ci: `test-github-install.yml` builds both declared platforms. It is the only
  workflow that resolves through the manifest rather than through `file://`
  paths, which is why this went unseen; it is now the place it cannot.

No API change. If you are on ESP32, 2.1.1 resolves `AsyncTCP` through
`ESPAsyncWebServer` instead of directly, which may pick a newer version within
the same major.

---

## [2.1.0] - 2026-08-23

### ⚠️ Breaking Changes — one of them needs your attention

**`SystemConfig::otaPassword` is removed, and setting it never protected anything.**

If you followed the FullStack example's *Security Best Practices* section and wrote
`config.otaPassword = "MyStr0ng!P@ssw0rd"`, **your OTA endpoint was never
protected**. The field was assigned to `OTAConfig::bearerToken`, which no code
path ever read. That wiring was itself a past "fix" (R20 in 2.0.0), connecting a
dead field to another dead field.

To actually protect firmware upload, enable WebUI authentication:

```cpp
config.enableWebUI = true;
webuiConfig.enableAuth = true;
webuiConfig.username = "admin";
webuiConfig.password = "...";
```

Both `/ota/upload` and `/api/ota/upload` now require those credentials, checked on
the first upload chunk, before any byte reaches flash.

**Other removals**, none of which ever did anything:

- `OTAConfig`: `requireTLS`, `bearerToken`, `basicAuthUser`, `basicAuthPassword`,
  `rootCA`, `signaturePublicKey` (SEC-1, DC-7). No code path read them. Transport
  security belongs in the `ManifestFetcher` / `Downloader` callbacks you install —
  that is where the HTTP client is.
- `OTAEvents::EVENT_COMPLETE` (DC-6) — use `EVENT_COMPLETED`, whose payload now
  carries the fields both events used to split between them.
- `HAL::IStorage` gains a pure virtual `maxEntries()`. Only affects out-of-tree
  implementations of that interface; the three in-tree backends are updated.

### Security

- fix(ota): `/ota/upload` and `/api/ota/upload` require WebUI authentication
  (SEC-3) [HIGH]. Previously any network client could POST firmware and have it
  written to flash. Checked on the first chunk; a failed check aborts the update
  rather than letting the remaining chunks through.
- fix(system): the LED component was initialised outside `ComponentRegistry`,
  which skips already-initialised components — and that skipped branch is the
  only place EventBus and Core are injected. The component ran with both pointers
  null (BUG-23) [HIGH].

### Bug Fixes

**Storage**
- fix(storage): getters consult the cache instead of always hitting the backend
  (BUG-15) [HIGH]. Note: when a key is absent from both cache and backend, the
  caller's default is cached — use `put()` to set canonical values.
- fix(storage): `RAMOnlyStorage::putBytes()` stored the *length* in place of the
  content and returned success for data it discarded (BUG-17) [MEDIUM].
- fix(storage): `RAMOnlyStorage` uint64 round-trip no longer truncates (BUG-16)
  [MEDIUM].
- fix(storage): entry counts come from the backend rather than from cache size,
  and blob capacity is released rather than merely cleared.

**NTP**
- fix(ntp): SNTP server names live in buffers that outlive the client
  (BUG-4) [HIGH]. `esp_sntp_setservername()` keeps the pointer it is given.
- fix(ntp): a single sync threshold, delegated to `HAL::NTP::isSynced()`
  (BUG-5) [HIGH].
- fix(ntp): `bootTime` width matches `getMillis()` (BUG-6) [HIGH]. Private
  member; no API change.

**MQTT and RemoteConsole**
- fix(mqtt): the broker address lives in a buffer the component owns
  (BUG-8) [MEDIUM]. PubSubClient keeps the pointer given to `setServer()` without
  copying it.
- fix(remoteconsole): telnet input is bounded in both directions (BUG-22) [HIGH]
  — at most 512 bytes read per `loop()` call, and the command buffer is capped.
  Bounding the read alone left the heap open to a client that never sends a
  newline.

### CI

The repository had 29 test suites that no workflow ran, and compiled only
`esp32dev` while declaring three targets.

- ci: run every native suite — 12 projects, 567 test cases (CI-1) [HIGH]
- ci: build `esp32dev`, `esp8266dev` and `esp32c3` (CI-2) [HIGH]. The ten
  ESP8266-specific files had never been compiled by anything; they were sound.
- ci: declare the `DomoticsCore-Core` dependency in Storage, SystemInfo and OTA
  (CI-3) [HIGH]
- ci: `actions/checkout@v4`, `actions/setup-python@v5` (CI-5)
- fix(example): FullStack uses the stock `min_spiffs.csv` (CI-9). Same firmware,
  ceiling raised from 1,572,864 to 1,966,080 bytes — 66.3% instead of 82.9% on
  ESP32-C3.

`main` now requires six checks. Known gap: the install-from-GitHub witness is
still `esp32dev`-only, because the root manifest pulls the ESP32-only `AsyncTCP`
unconditionally (CI-8, open).

### Documentation

- docs: six documents still described the removed OTA fields as working security
  — including a "TLS and Certificate Configuration" section stating that
  `requireTLS` rejected non-HTTPS URLs. Removing the fields without correcting
  the documentation would have had readers trust the protection twice.
- docs: `docs/CODE-ROADMAP.md` gains a Delivery section recording how these lots
  land and, next to what CI proves, what it does not.

### Component Versions

| Component | Version | |
|-----------|---------|---|
| **DomoticsCore** (root) | **2.1.0** | breaking removals |
| Core | 1.5.3 | unchanged |
| WebUI | 1.5.1 | unchanged |
| LED | 1.4.1 | unchanged |
| Storage | **1.5.0** | `IStorage` gains a pure virtual |
| MQTT | **1.4.3** | |
| HomeAssistant | 2.0.1 | unchanged |
| OTA | **1.5.0** | six config fields removed |
| NTP | **1.3.1** | |
| RemoteConsole | **1.4.3** | |
| Wifi | 1.4.2 | unchanged |
| System | **1.5.0** | `otaPassword` removed |
| SystemInfo | **1.4.1** | |

---

## [2.0.1] - 2026-03-11

### Bug Fixes (Roadmap v2 Batch Remediation — 20 items)

**Security**
- fix(ota): SHA256 mismatch now calls `abort()` to rollback corrupted firmware (SEC-2) [CRITICAL]

**Memory Safety (Constitution XIV)**
- fix(core,webui,wifi): add `shrink_to_fit()` after size-reducing operations (MEM-1)
- fix(system): bound `stateCallbacks` to max 8 entries
- fix(wifi): `scanNetworks` uses `reserve(n)` for exact allocation

**ODR Violations**
- fix(mqtt): `inline` on `MQTTComponent::instance` static member (BUG-7)
- fix(ha): `inline constexpr` on HAEvents topic strings (BUG-12)
- fix(ota): `inline` on static variables in Update headers (BUG-20)

**Code Safety**
- fix(core): `static_assert(is_trivially_copyable)` on EventBus publish (BUG-1)
- fix(core): `LoggerCallbacks` now uses ID-based add/remove — was clearing ALL (BUG-3)
- fix(mqtt): clamp QoS values >2 in publish, subscribe, and lwtQoS (BUG-9)
- fix(storage): null guard on `putBlob()` (BUG-14)
- fix(led): `fmod()` wrapping for effectPhase instead of reset to 0 (BUG-18)
- fix(webui): SSE broadcast log level WARNING → DEBUG (SSE-1)

**Dead Code Removal**
- fix(ha): remove dead `volatile bool publishing` (BUG-11/DC-3b)
- fix(ha): `mqttPublish()` → `void` — always returned true (BUG-10)
- fix(webui,mqtt): remove pointless `doc.shrinkToFit()` after serialization (DC-8)

### Component Versions

| Component | Version |
|-----------|---------|
| **DomoticsCore** (root) | 2.0.1 |
| Core | 1.5.3 |
| WebUI | 1.5.1 |
| LED | 1.4.1 |
| Storage | 1.4.3 |
| MQTT | 1.4.2 |
| HomeAssistant | 2.0.1 |
| OTA | 1.4.2 |
| RemoteConsole | 1.4.2 |
| Wifi | 1.4.2 |
| System | 1.4.2 |

---

## [2.0.0] - 2026-03-09

### Breaking Changes

- **HomeAssistant: Virtual dispatch replaces callbacks** (R24/R26)
  - `addSwitch()`, `addSensor()`, etc. no longer accept callback parameters
  - Command handling via `handleCommand()` virtual method override or `ha/command` EventBus topic
  - All HA entity callbacks removed — migrate to `HACommandEvent` event subscription

### Migration from 1.x

**Before (callbacks):**
```cpp
ha.addSwitch("relay", "Relay", [](bool state) { digitalWrite(PIN, state); });
```

**After (EventBus):**
```cpp
ha.addSwitch("relay", "Relay");
core.on<HACommandEvent>("ha/command", [](const HACommandEvent* evt) {
    if (strcmp(evt->entityId, "relay") == 0) {
        digitalWrite(PIN, evt->payload[0] == '1');
    }
});
```

### Bug Fixes

- fix(examples): replace `char[]` direct assignment with setter calls for HAConfig
- fix(ci): rewrite `clean_examples.py` to eliminate recursive `.pio` nesting
- fix(ci): prevent recursive `.pio` nesting and sconsign corruption
- fix(core,wifi,storage): resolve pre-existing test/build failures

### Component Versions

| Component | Version |
|-----------|---------|
| **DomoticsCore** (root) | 2.0.0 |
| **DomoticsCore-HomeAssistant** | 2.0.0 |
| All other components | unchanged from 1.9.0 |

---

## [1.9.0] - 2026-03-07

### New Features

- **HomeAssistant: Alarm Control Panel** — full MQTT discovery support with ARM/DISARM/PENDING/TRIGGERED states
- **Storage: Change notifications** — `EVENT_CHANGED` + `StorageChangedEvent` emitted on value changes (M15)
- **Core: `Core::emit()` sticky parameter** — parity with `IComponent::emit()` (M11)

### Code Quality (Roadmap Remediation)

#### Memory Safety (Constitution XIV)
- fix(core): complete `EventBus::reset()` — now clears `wildcardTopicSubscriptions`, `lastByTopic`, `pendingByTopic` (M9)
- fix(core): `unsubscribe()`/`unsubscribeOwner()` now cover wildcard subscriptions (M10)
- fix(memory): `shrink_to_fit()` after all container `erase()`/`clear()` operations — EventBus, MQTT queue, RemoteConsole clients (R1, R2, R4)
- fix(ha): replace String concatenation in topic generation with `snprintf()` zero-heap API (R5)
- feat(ha): HAConfig migrated from `String` fields to fixed-size `char[]` arrays — zero heap fragmentation on ESP8266 (R6)
- fix(system,rc,storage): replace String concatenation in log hot paths with `snprintf()` + static buffers (R7)

#### HAL Isolation (Constitution IX)
- fix(system): replace direct `millis()` with `HAL::Platform::getMillis()` (R8/M16)
- fix(rc): replace blocking `HAL::delay(100)` in reboot handler with non-blocking reboot flag (R9)

#### Dead Code Removal (Constitution IV)
- fix(mqtt): remove unimplemented `isValidTopic()` declaration (R17)
- fix(mqtt): enforce `maxQueueSize`, `publishRateLimit`, `maxSubscriptions` config fields (R18)
- fix(ntp): remove unused `retryDelayMs` config field (R19)
- fix(system): wire `otaPassword` config to OTAConfig (R20)
- fix(rc): implement `requireAuth`/`password`/`allowCommands` enforcement (R21)
- fix(led): remove dead `effectDirection` field (R22)
- fix(storage): remove dead WebUI `#if` block (R23)

#### Anti-Patterns (Constitution XIII)
- docs: document MemoryManager singleton as accepted exception (R14)
- docs: document MQTT static instance as accepted exception (R15)
- docs: document System `__has_include()` as intentional deviation (R16)

#### Bug Fixes
- fix(ha): `HAEntityAddedEvent` struct used in all `addXxx()` methods — consistent event emission (M19, C21)
- fix(led): `metadata.name` changed from `"LEDComponent"` to `"LED"` (M12)
- fix(core): `ResetReason` enum class with type-safe operators (R25)

### Component Versions

| Component | Version |
|-----------|---------|
| **DomoticsCore** (root) | 1.9.0 |
| **DomoticsCore-Core** | 1.5.2 |
| **DomoticsCore-HomeAssistant** | 1.6.1 |
| **DomoticsCore-LED** | 1.4.0 |
| **DomoticsCore-Storage** | 1.4.2 |
| **DomoticsCore-MQTT** | 1.4.1 |
| **DomoticsCore-RemoteConsole** | 1.4.1 |
| **DomoticsCore-System** | 1.4.1 |
| **DomoticsCore-OTA** | 1.4.1 |
| **DomoticsCore-NTP** | 1.3.0 |
| **DomoticsCore-WiFi** | 1.4.1 |

---

## [1.6.0] - 2026-02-11

### New Features

- **ESP32-C3 full support**: USB CDC serial, platform detection, all components validated
- **MemoryManager**: Device-agnostic memory adaptation for ESP32/ESP8266/native platforms
- **HeapTracker**: Memory leak detection infrastructure for native and hardware testing
- **WebUI SSE dual-mode**: Server-Sent Events transport alongside WebSocket
- **RemoteConsole WebUI**: Web-based console configuration (port, log level controls)
- **Filesystem HAL**: Unified filesystem abstraction (SPIFFS/LittleFS) across platforms
- **Chart field type**: Native canvas-based real-time charts in WebUI frontend

### ESP8266 Support

- Full HAL abstractions for WiFi, Storage (LittleFS), NTP, SystemInfo, LED, MQTT, OTA, RemoteConsole
- WebUI optimized for ~80KB RAM constraint
- Memory leak tests for ESP8266 heap validation
- WiFi mode icons and STA activation fixes

### Bug Fixes

- **RemoteConsole**: Replace `std::deque` with circular buffer to prevent memory leak
- **WebUI**: Fix timezone dropdown, rate limiting, password masking
- **WebUI**: Fix memory leaks with zero-copy `getContextAtRef` schema generation
- **WebUI**: Optimize memory with `const char*` fields and schema caching
- **Platform_HAL**: Fix `DOMOTICS_LOG_BUFFER_SIZE` default after platform includes
- **MQTT**: Refactor event structures to use fixed-size buffers for safe EventBus memcpy

### Refactoring

- **SystemInfo**: Merge static info into `system_info` context, optimize `getWebUIData()`
- **NTP**: Merge dashboard context into header info, reduce to 2 contexts
- **Events**: Split component events into dedicated headers per module
- **HAL**: Extract common Arduino utilities to `Platform_Arduino.h`
- **Examples**: Remove `ARDUINOJSON_ENABLE_PROGMEM=0` flag, replace `Arduino.h` with HAL abstractions

### Component Versions

| Component | Version |
|-----------|---------|
| **DomoticsCore** (root) | 1.6.0 |
| **DomoticsCore-Core** | 1.5.0 |
| **DomoticsCore-WebUI** | 1.5.0 |
| **DomoticsCore-Wifi** | 1.4.1 |
| **DomoticsCore-System** | 1.4.1 |
| **DomoticsCore-Storage** | 1.4.1 |
| **DomoticsCore-RemoteConsole** | 1.4.1 |
| **DomoticsCore-OTA** | 1.4.1 |
| **DomoticsCore-MQTT** | 1.4.0 |
| **DomoticsCore-HomeAssistant** | 1.4.0 |
| **DomoticsCore-SystemInfo** | 1.4.0 |
| **DomoticsCore-NTP** | 1.3.0 |
| **DomoticsCore-LED** | 1.3.0 |

---

## [1.5.0] - 2025-12-18

### 🔧 Bug Fixes

- **EventBus cleanup**: `ComponentRegistry::shutdownAll()` and `removeComponent()` now properly call `unsubscribeOwner()` to prevent memory leaks
- **Storage HAL**: Fixed `sprintf` → `snprintf` for bounds safety in hex encoding
- **bump_version.py**: Fixed regex group reference bug with version numbers containing digits

### 🧪 Testing Infrastructure

- **Isolated unit tests**: 37 tests across 5 components (NTP:7, MQTT:7, HA:7, WebUI:8, OTA:8)
- **Mock infrastructure**: Created mocks for WiFiHAL, MQTTClient, EventBus, Storage, NTPClient, AsyncWebServer
- **CI integration**: `local_ci.sh` now runs isolated tests automatically
- All tests run on native platform without hardware/network dependencies

### 🛠️ Development Tools

- **spec-kit integration**: Added `.windsurf/workflows/` with speckit workflows for specification-driven development
  - `/speckit.specify` - Create/update feature specifications
  - `/speckit.plan` - Generate implementation plans
  - `/speckit.tasks` - Generate actionable task lists
  - `/speckit.implement` - Execute implementation with progress tracking
  - `/speckit.analyze` - Cross-artifact consistency analysis
  - `/speckit.checklist` - Custom checklist generation
  - `/speckit.clarify` - Specification clarification
  - `/speckit.constitution` - Project constitution management

### 📋 Known Issues (Documented)

- **EventBus not thread-safe**: No mutex protection on ESP32 dual-core (low risk - callbacks run on same core)
- **const_cast in MQTT**: PubSubClient::connected() not const (library limitation)
- **Lambda [this] captures**: Safe when component lifecycle managed by Core

### 📦 Version Bumps

- **DomoticsCore-Core**: 1.3.0 → 1.4.0 (minor - EventBus cleanup feature)
- **DomoticsCore-Storage**: 1.3.2 → 1.3.3 (patch - sprintf fix)
- **Root library**: 1.4.0 → 1.5.0 (minor)

---

## [1.4.0] - 2025-12-17

### ✨ New Features

#### BootDiagnostics (SystemInfo + System + Storage)

Persistent boot diagnostics for debugging unexpected reboots without serial access.

**Architecture:**
- **SystemInfo**: Captures volatile data at boot (reset_reason, heap)
- **System**: Orchestrates persistence via Storage component
- **Storage**: Persists boot_count and reset info (uses HAL abstraction)

**Data Captured/Persisted:**
- `boot_count`: Incrementing boot counter (persisted via Storage)
- `last_reset_reason`: ESP32 reset reason code (captured + persisted)
- `last_boot_heap`: Free heap at boot time (captured + persisted)
- `last_boot_min_heap`: Minimum free heap at boot (captured + persisted)

**Reset Reason Mapping:**
Human-readable strings for all ESP32 reset reasons:
- Power-on, Software reset, Panic/Exception
- Interrupt watchdog, Task watchdog, Other watchdog
- Deep sleep wake, Brownout, External reset, SDIO reset

**API:**
```cpp
const BootDiagnostics& diag = systemInfo->getBootDiagnostics();
Serial.printf("Boot #%u, Reset: %s\n", diag.bootCount, diag.getResetReasonString().c_str());
if (diag.wasUnexpectedReset()) {
    Serial.println("Warning: Previous boot ended unexpectedly!");
}
```

**RemoteConsole Command:**
```
> bootdiag
Boot Diagnostics:
  Boot Count: 42
  Reset Reason: Power-on
  Boot Heap: 245760 bytes
  Boot Min Heap: 245760 bytes

Persisted Data:
  boot_count: 42
  last_reset: 1
  last_heap: 245760
  last_minheap: 245760
```

**Configuration:**
```cpp
SystemInfoConfig config;
config.enableBootDiagnostics = true;   // Enable capture (default: true)
// Persistence handled automatically by System via Storage component
```

### 🐛 Bug Fixes

#### HomeAssistant: `isReady()` Always Returning False (Issue #2)

**Problem:** `isReady()` always returned `false` because `availabilityPublished` was never set to `true` after successfully publishing availability.

**Fix:** Added `availabilityPublished = available;` in `setAvailable()` after successful MQTT publish.

**Impact:** Code relying on `isReady()` now correctly reflects component readiness.

### ⚡ Performance

#### Storage: Reduced Periodic Log Verbosity (Issue #1)

**Problem:** Storage status logs were emitted every 30 seconds, creating noise and potentially masking important warnings.

**Fix:** Increased `statusTimer` interval from 30 seconds to 5 minutes (300s), matching the maintenance timer.

### 🔄 Component Versions

| Component | Previous | New |
|-----------|----------|-----|
| **DomoticsCore** | 1.3.3 | 1.4.0 |
| **DomoticsCore-System** | 1.3.1 | 1.4.0 |
| **DomoticsCore-SystemInfo** | 1.3.0 | 1.4.0 |
| **DomoticsCore-HomeAssistant** | 1.2.2 | 1.2.3 |
| **DomoticsCore-Storage** | 1.3.1 | 1.3.2 |

### 📚 References

- Closes #1 (BootDiagnostics + Storage verbosity)
- Closes #2 (HomeAssistant isReady() bug)

---

## [1.3.3] - 2025-12-12

### 🐛 Bug Fixes

- PlatformIO Registry: include WebUI build script (`DomoticsCore-WebUI/embed_webui.py`) and WebUI sources (`DomoticsCore-WebUI/webui_src`) in the exported package

## [1.3.2] - 2025-12-03

### ⚡ Performance

- WebUI: use a static 8KB buffer for WebSocket updates

### ✨ Improvements

- WebUI: add JS/CSS/HTML minification before gzip embedding

### 🐛 Bug Fixes

- MQTT: fix enabled persistence and storage key registration

### 📝 Notes

- Release history around 1.3.x was rebuilt during stabilization; `v1.3.3` is the authoritative tag for the current `main` lineage.

## [1.3.0] - 2025-11-30

### 🏗️ Architecture: Hardware Abstraction Layer (HAL)

Complete HAL refactoring for ESP8266 portability preparation.

#### HAL Files Structure
- **Platform_HAL.h**: Platform detection macros, `getChipId()`, `restart()`, `getFreeHeap()`, `getChipModel()`, `getChipRevision()`, `getCpuFreqMHz()`, `SHA256` class
- **Wifi_HAL.h**: WiFi functions + `NetworkClient`, `SecureNetworkClient` type aliases
- **Storage_HAL.h**: `PlatformStorage` abstraction (Preferences/LittleFS)
- **SystemInfo_HAL.h**: System metrics abstraction
- **NTP_HAL.h**: Time synchronization abstraction

#### Architectural Improvements
- **All platform conditionals** (`#if DOMOTICS_PLATFORM_*`) now only in `*_HAL.h` files
- **MQTT storage removed**: Config persistence now handled by SystemPersistence (consistent with other components)
- **No direct ESP/WiFi calls** outside HAL files
- **Component dependencies updated**: MQTT and RemoteConsole now depend on Wifi component

### 🔧 Components Updated (all to v1.3.0)
- Core, MQTT, OTA, WiFi, Storage, System, WebUI, RemoteConsole, SystemInfo, NTP

### 📦 Dependency Changes
- `DomoticsCore-MQTT` now requires `DomoticsCore-Wifi`
- `DomoticsCore-RemoteConsole` now requires `DomoticsCore-Wifi`

### 🐛 Bug Fixes
- Fixed cross-component HAL dependencies in examples
- Fixed `getChipRevision()` missing from Platform_HAL

---

## [1.2.1] - 2025-11-14

### 🚨 Breaking Changes

**EventBus-Only Communication** - MQTT and HomeAssistant components now use EventBus exclusively

#### MQTT Component
- **REMOVED:** Direct callback methods (`onConnect`, `onDisconnect`, `onMessage`)
- **NEW:** EventBus-based communication via topics
  - Emits: `mqtt/connected`, `mqtt/disconnected`, `mqtt/message`
  - Listens: `mqtt/publish`, `mqtt/subscribe`
- **Migration:** Use `core.on<>()` and `core.emit()` for event handling
- **See:** `MIGRATING_TO_V1.2.md` for detailed migration guide

#### HomeAssistant Component
- **REMOVED:** `MQTTComponent*` parameter from constructor
- **NEW:** EventBus-based MQTT communication (no direct dependency)
- **Before:** `HomeAssistantComponent(mqttPtr, haConfig)`
- **After:** `HomeAssistantComponent(haConfig)`
- **Impact:** Fully decoupled from MQTT component

### ✨ New Features

#### Core EventBus Helpers
- **NEW:** `Core::on<>()` and `Core::emit()` methods for cleaner API
- **Before:** `core.getEventBus().subscribe()` / `core.getEventBus().publish()`
- **After:** `core.on<bool>("topic", callback)` / `core.emit("topic", data)`
- **Impact:** Consistent API between Core and IComponent

### 🐛 Critical Bug Fixes

#### Bug #1: EventBus Listener Registration
- **Problem:** EventBus listeners registered AFTER configuration checks
- **Impact:** Discovery/subscriptions failed after WebUI configuration (reboot required)
- **Fix:** Listeners now registered BEFORE configuration checks
- **Result:** Discovery works immediately after WebUI config (no reboot needed)

#### Bug #2: PubSubClient Callback Registration  
- **Problem:** `mqttClient.setCallback()` called AFTER configuration checks
- **Impact:** Incoming MQTT messages silently dropped (switch commands not received)
- **Fix:** Callback registered BEFORE configuration checks
- **Result:** All MQTT messages properly received

### ✨ Improvements

- **Architecture:** Complete EventBus decoupling for inter-component communication
- **API Consistency:** Same `on<>()` / `emit()` API in Core and IComponent
- **Modularity:** Components can be tested independently
- **Maintainability:** Reduced tight coupling and component dependencies
- **Examples:** Updated all MQTT/HomeAssistant examples to use EventBus
- **Documentation:** Added comprehensive EventBus architecture guide

### 📚 Documentation

- **NEW:** `docs/reference/eventbus-architecture.md` - Complete EventBus reference
- **NEW:** Migration notes from v1.1.x (the release notes in this file; no separate migration folder)
- **REORGANIZED:** Documentation structure with guides/ and reference/ folders
- **UPDATED:** All component examples with EventBus usage
- **UPDATED:** Component README files with new APIs

### 🔄 Component Versions

- **DomoticsCore-MQTT:** 1.0.1 → 1.2.0
- **DomoticsCore-HomeAssistant:** 1.0.2 → 1.2.0  
- **DomoticsCore-System:** 1.0.2 → 1.2.0
- **DomoticsCore-Core:** 1.1.4 → 1.2.0

### 📦 Migration Required

This is a breaking release. See the release notes above for migration instructions.

---

## [1.1.4] - 2025-11-07

### 🔧 Architecture Improvements

**Unified Component Metadata System** - Simplified component identification

#### Changes
Refactored component metadata initialization for consistency and proper dependency resolution.

**Before (inconsistent):**
- Some components: `getName()` override returning hardcoded string
- Other components: `metadata.name` in `begin()` (too late for dependency resolution)
- Mixed approach created confusion and potential bugs

**After (unified):**
```cpp
// All components now initialize metadata in constructor
ComponentName() {
    metadata.name = "ComponentName";
    metadata.version = "1.0.0";
    metadata.author = "DomoticsCore";
    metadata.description = "Component description";
}
```

#### Benefits
- ✅ **Consistency:** All components use same pattern
- ✅ **Early availability:** Metadata ready before dependency resolution
- ✅ **Cleaner API:** Removed redundant `getName()` and `getVersion()` overrides
- ✅ **Direct access:** `component->metadata.name` instead of `component->getName()`
- ✅ **Simpler:** One source of truth (metadata struct)

#### Components Updated
All components now follow unified pattern:
- LED, Storage, Wifi, NTP, WebUI, OTA, MQTT, HomeAssistant
- SystemInfo, RemoteConsole, System

#### Technical Details
- Made `metadata` and `config` public in `IComponent` for external access
- Removed `getName()` and `getVersion()` virtual methods
- All metadata initialization moved to constructors
- Updated all WebUI providers to use `metadata.name` and `metadata.version`
- Added `eventBus()` helper method to `IComponent` for direct EventBus API access

**Result:** Cleaner, more maintainable codebase with proper early metadata initialization.

#### Examples Tested
All examples compile and work correctly:
- ✅ FullStack (1.38MB flash, 88.2%)
- ✅ WebUIOnly (1.04MB flash, 79.6%)
- ✅ CoreWithDummyComponent (320KB flash, 24.4%)
- ✅ 03-EventBusBasics (313KB flash, 23.9%)
- ✅ 04-EventBusCoordinators (315KB flash, 24.0%)
- ✅ 05-EventBusTests (315KB flash, 24.1%)

---

## [1.1.3] - 2025-11-01

### ✨ New Features

**Storage Namespace Configuration** - Project isolation for NVS storage

#### Feature
Configurable storage namespace for better project isolation on shared devices.

**System-level:**
```cpp
SystemConfig sysConfig = SystemConfig::standard();
sysConfig.storageNamespace = "watermeter";  // Custom namespace instead of "domotics"
System system(sysConfig);
```

**Component-level:**
```cpp
StorageConfig config;
config.namespace_name = "myproject";
auto storage = new StorageComponent(config);
```

#### Benefits
- ✅ **Isolation:** Multiple projects on same device without key conflicts
- ✅ **Clarity:** Each project has its own namespace
- ✅ **Development:** Easier to test multiple firmwares
- ✅ **Backward compatible:** Defaults to "domotics"

#### Testing
New unit test: `DomoticsCore-Storage/tests/namespace-isolation/`
- Tests namespace isolation with two Storage instances
- Validates same keys store different values in different namespaces
- Tests all data types (String, Int, Bool, Float, ULong64)
- Validates clear() per namespace
- Automated pass/fail with assertion macros

**Test Results:**
- ✅ All namespace isolation tests pass
- ✅ FullStack example compiles with namespace config
- ✅ Backward compatible (defaults to "domotics")

---

## [1.1.2] - 2025-11-01

### 🐛 Bug Fixes

**Fixed:** WifiComponent AP mode broken after v1.1.1 refactoring

#### Problem
- AP configured and logs showed "AP started: FullStackDevice-ac89 (IP: 192.168.4.1)"
- But AP not visible/accessible, system showed IP: 0.0.0.0
- FullStack example affected (any config with AP + empty STA credentials)

#### Root Cause
In `Wifi.h::begin()`, the code always set `WiFi.mode(WIFI_STA)` at the beginning, overriding the AP mode that was configured earlier via `enableAP()`. When SSID was empty, `begin()` returned early without restoring the mode, leaving WiFi in inconsistent state.

#### Solution
Added AP mode detection in `begin()`:
```cpp
// If AP already enabled, don't override mode
if (ssid.isEmpty() && apEnabled) {
    DLOG_I(LOG_WIFI, "No STA credentials - AP-only mode");
    return ComponentStatus::Success;  // Keep AP mode
}
```

**Result:** AP mode now works correctly with empty STA credentials.

#### Testing
- ✅ FullStack example: AP visible at 192.168.4.1
- ✅ WebUI accessible at http://192.168.4.1:80
- ✅ Telnet accessible at 192.168.4.1:23

---

## [1.1.1] - 2025-10-31

### 🎯 Eliminated Early-Init Requirement

**Major Improvement:** Refactored WifiComponent and System to eliminate Storage early-init pattern.

#### WifiComponent Enhancements

**New Features:**
```cpp
// Constructor now accepts empty credentials
WifiComponent wifi;  // Create without credentials
wifi.setCredentials("MySSID", "password");  // Configure later

// Automatic connection in afterAllComponentsReady()
void afterAllComponentsReady() override {
    // Connects to WiFi if credentials were set via setCredentials()
}
```

**Changes:**
- Constructor parameter `ssid` is now optional (defaults to empty)
- Added `setCredentials(ssid, password)` method for late configuration
- `begin()` skips connection if SSID is empty (waits for setCredentials)
- `afterAllComponentsReady()` connects if credentials set after begin()

#### System Improvements

**Before (v1.1.0):** Storage early-init required
```cpp
// Storage initialized BEFORE core.begin() to load WiFi credentials
storage->begin();  // Early-init
storage->setActive(true);
config.wifiSSID = storage->getString("wifi_ssid", "");
auto wifi = new WifiComponent(config.wifiSSID, config.wifiPassword);
core.begin();
```

**After (v1.1.1):** Clean component initialization
```cpp
// All components registered normally
core.addComponent(std::make_unique<StorageComponent>());
core.addComponent(std::make_unique<WifiComponent>());  // Empty credentials OK
core.begin();  // All components initialized in dependency order

// Load credentials AFTER core.begin() (Storage is ready)
auto* storage = core.getComponent<StorageComponent>("Storage");
auto* wifi = core.getComponent<WifiComponent>("Wifi");
wifi->setCredentials(storage->getString("wifi_ssid", ""), 
                     storage->getString("wifi_password", ""));
```

**Result:**
- ✅ Storage early-init eliminated
- ✅ Only LED early-init remains (justified for boot error visualization)
- ✅ Cleaner code, easier to understand
- ✅ Better separation of concerns

#### Documentation Updates

- Roadmap: Marked early-init elimination as implemented
- Technical notes: Updated to reflect new pattern
- Examples: All compile successfully with new pattern

#### Testing

- ✅ Minimal example: 860KB flash, 45KB RAM
- ✅ Backward compatible: Existing code with credentials in constructor still works
- ✅ New pattern validated: Empty credentials + setCredentials() works

---

## [1.1.0] - 2025-10-31

### ✨ New Features

#### Lifecycle Callback: afterAllComponentsReady()

**Problem Solved:** Need clean separation between internal init and dependency setup.

**New Lifecycle Hook:**
```cpp
class MyComponent : public IComponent {
    std::vector<Dependency> getDependencies() const override {
        return {{"Storage", false}, {"MQTT", false}};  // Optional dependencies
    }
    
    ComponentStatus begin() override {
        // Internal initialization only (GPIO, state)
        pinMode(PIN, INPUT);
        return ComponentStatus::Success;
    }
    
    void afterAllComponentsReady() override {
        // ALL components guaranteed available here!
        storage_ = getCore()->getComponent<StorageComponent>("Storage");
        mqtt_ = getCore()->getComponent<MQTTComponent>("MQTT");
        // Framework logs if optional dep missing
    }
};
```

**Benefits:**
- Clear separation: `begin()` = internal init, `afterAllComponentsReady()` = dependency setup
- Framework guarantees all components (including built-ins) are ready
- More intuitive than defensive null checks everywhere
- Non-breaking: virtual with default empty implementation

**Lifecycle Order:**
1. `begin()` - Internal initialization (all components)
2. `afterAllComponentsReady()` - Dependency setup (all components)
3. `loop()` - Normal operation

**Files Changed:**
- `IComponent.h`: Added `afterAllComponentsReady()` virtual method
- `ComponentRegistry.h`: Call hook after all components initialized

---

## [1.0.3] - 2025-10-31

### ✨ New Features

#### Optional Dependencies Support

**Problem Solved:** Custom components couldn't declare built-in dependencies without workarounds.

**Enhanced `getDependencies()` API:**
```cpp
// Simple case - all required (implicit)
std::vector<Dependency> getDependencies() const override {
    return {"ComponentA", "ComponentB"};  // Implicit required=true
}

// Advanced case - mix of required and optional
std::vector<Dependency> getDependencies() const override {
    return {
        {"Storage", false},      // Optional - won't fail if missing
        {"MQTT", false},         // Optional  
        {"MyCustomComp", true}   // Required - init fails if missing
    };
}
```

**Benefits:**
- Explicit intent (required vs optional)
- Framework logs informative messages for missing optional deps
- Implicit conversion from `String` for backward compatibility
- Better than defensive null checks everywhere

**Implementation:**
- Added `Dependency` struct with `name` and `required` flag
- Implicit conversion from `String` (defaults to required=true)
- ComponentRegistry checks optional deps but doesn't fail
- Logs INFO when optional dep missing, ERROR for required

**Files Changed:**
- `IComponent.h`: Enhanced `getDependencies()` to return `Dependency` objects
- `ComponentRegistry.h`: Updated dependency resolution to support optional deps

---

## [1.0.2] - 2025-10-30

### ✨ Lazy Core Injection - Enhanced Flexibility

**Problem Solved:** Components can now be registered at any time, even after `begin()`!

#### 🎯 Technical Solution

Implemented **lazy Core injection** to eliminate registration order constraints:

**Before (rigid order required):**
```cpp
// Had to register before begin()
core.addComponent(...);  // MUST be here
core.begin();            // Or crash!
```

**After (flexible - works anytime):**
```cpp
// Can register anytime!
core.begin();
// ... later ...
core.addComponent(...);  // Works perfectly! Core injected on first getCore() call
```

**How it works:**
1. `ComponentRegistry` is injected immediately when component is registered
2. `getCore()` uses lazy injection - fetches Core from registry on first access
3. Zero overhead: one `if` check per `getCore()` call
4. Memory cost: +4 bytes per component for registry pointer

**Files Changed:**
- `DomoticsCore-Core/include/DomoticsCore/IComponent.h` - Added `__dc_registry` member
- `DomoticsCore-Core/src/IComponent.cpp` - Lazy `getCore()` implementation
- `DomoticsCore-Core/include/DomoticsCore/ComponentRegistry.h` - Inject registry on registration

#### 📚 Documentation

Updated `docs/guides/custom-components.md`:
- Enhanced `getDependencies()` limitations section
- Component initialization timeline diagram
- Defensive programming patterns for built-in dependencies
- Removed registration order warnings (no longer needed!)

**Key Points:**
- `getDependencies()` works for custom → custom dependencies
- Use null checks for built-in components (Storage, MQTT, WiFi, etc.)
- Built-ins are registered during `begin()`, customs before

### 🎓 Real-World Validation

**From Production Use (WaterMeter Project):**
- ✅ ESP32 WaterMeter v0.5.1 running in production
- ✅ Lazy injection tested and verified
- ✅ Zero crashes, perfect stability
- ✅ Flexibility without complexity

### 🚀 Benefits

- **Zero crashes**: No more `nullptr` access errors
- **Developer friendly**: Register components in any order
- **Minimal overhead**: Single `if` check per `getCore()` call
- **Backward compatible**: Existing code works without changes
- **Production proven**: Real-world tested

---

## [1.0.1] - 2025-10-30

### ✨ New Features

#### Core Access in Components (HIGH Priority)
- **Automatic Core Injection**: Components now receive automatic Core reference via `getCore()`
- **No More Boilerplate**: Eliminates manual `setCore()` calls in user projects
- **Consistent Pattern**: Same injection mechanism as EventBus (`__dc_core`)
- **Backward Compatible**: Fully additive, no breaking changes

**Before (Manual):**
```cpp
class MyComponent : public IComponent {
private:
    Core* core_ = nullptr;
public:
    void setCore(Core* c) { core_ = c; }
};
// In main.cpp - manual injection required
myComponent->setCore(&domotics->getCore());
```

**After (Automatic):**
```cpp
class MyComponent : public IComponent {
public:
    ComponentStatus begin() override {
        auto* storage = getCore()->getComponent<StorageComponent>("Storage");
        // Core automatically injected by framework!
    }
};
```

#### Storage uint64_t Support (MEDIUM Priority)
- **Native uint64_t Methods**: Added `putULong64()` and `getULong64()`
- **Cleaner API**: No more blob workarounds for counters
- **Use Cases**: Pulse counters, timestamps, large values

**Before (Blob Workaround):**
```cpp
uint8_t buffer[8];
memcpy(buffer, &value, 8);
storage->putBlob("count", buffer, 8);
```

**After (Native Support):**
```cpp
storage->putULong64("pulse_count", g_pulseCount);
uint64_t count = storage->getULong64("pulse_count", 0);
```

### 📚 Documentation

- **New Guide**: `docs/guides/custom-components.md` - Comprehensive guide for creating custom components
  - Basic component structure
  - Accessing other components with `getCore()`
  - ESP32 ISR best practices (IRAM requirements)
  - Storage patterns (simple types, uint64_t, binary data)
  - Event Bus communication
  - Non-blocking timers
  - Complete real-world example (Water Meter Component)

### 🔧 Improvements

- **ComponentRegistry**: Enhanced to inject Core reference during initialization
- **IComponent**: Added protected `__dc_core` member and public `getCore()` helper
- **Build System**: Improved error messages in `embed_webui.py`

### 📦 Installation

GitHub installation remains simple:
```ini
lib_deps = https://github.com/JN0V/DomoticsCore.git#v1.0.1

build_unflags = -std=gnu++11
build_flags = -std=gnu++14
board_build.partitions = min_spiffs.csv
```

### 🙏 Acknowledgments

These enhancements come from real-world production use in the WaterMeter project, demonstrating DomoticsCore's readiness for IoT applications.

---

## [1.0.0] - 2025-10-27

### 🎉 First Stable Release

This is the first stable release of DomoticsCore with a complete modular architecture.

### ✨ Features

#### Core Architecture
- **Modular Component System**: Header-only components with zero overhead for unused features
- **Dependency Resolution**: Automatic topological sorting for component initialization
- **Component Registry**: Clean lifecycle management (begin/loop/shutdown)
- **Event Bus**: Inter-component communication with sticky events
- **Status Monitoring**: Component health tracking and diagnostics

#### Components Available

- **Core**: Essential framework with component registry and event bus
- **System**: High-level system orchestration with state management
- **WiFi**: Network connectivity with AP fallback mode
- **LED**: Visual status indication with multiple effects (blink, fade, pulse, breathing, rainbow)
- **Storage**: Persistent data management using NVS Preferences
- **RemoteConsole**: Telnet-based debugging console with log streaming
- **WebUI**: Modern web interface with real-time updates via WebSocket
- **NTP**: Network time synchronization
- **MQTT**: Message broker integration with auto-reconnection
- **OTA**: Secure over-the-air firmware updates
- **HomeAssistant**: Auto-discovery integration
- **SystemInfo**: Real-time system metrics and monitoring

#### System Features

- **LED Error Indicators**: Visual feedback for system states
  - BOOTING: Fast blink (200ms)
  - WIFI_CONNECTING: Slow blink (1000ms)
  - WIFI_CONNECTED: Pulse/heartbeat (2000ms)
  - SERVICES_STARTING: Fade (1500ms)
  - READY: Breathing (3000ms)
  - **ERROR: Fast blink (300ms)** ⚠️
  - OTA_UPDATE: Solid on
  - SHUTDOWN: Off

- **Error State Handling**: Components continue running even when initialization fails, allowing LED indicators and console access for debugging

- **Chunked Transfer Encoding**: WebUI schema endpoint supports large responses (>40KB) via chunked HTTP transfer

### 🏗️ Architecture

- **Examples Provided**:
  - FullStack: Complete system with all components
  - CoreOnly: Minimal setup
  - Component-specific examples for each module

### 🔧 Technical

- **ESP32 Platform**: Optimized for ESP32 microcontrollers
- **Build System**: PlatformIO with proper library dependency management
- **C++14**: Modern C++ features with template-based component system
- **Memory Efficient**: Components only consume resources when used

### 📦 Package Structure

```
DomoticsCore/
├── DomoticsCore-Core/           # Essential framework
├── DomoticsCore-System/         # System orchestration
├── DomoticsCore-WiFi/           # Network connectivity
├── DomoticsCore-LED/            # LED indicators
├── DomoticsCore-Storage/        # Persistent storage
├── DomoticsCore-RemoteConsole/  # Telnet console
├── DomoticsCore-WebUI/          # Web interface
├── DomoticsCore-NTP/            # Time sync
├── DomoticsCore-MQTT/           # MQTT client
├── DomoticsCore-OTA/            # OTA updates
├── DomoticsCore-HomeAssistant/  # HA integration
└── DomoticsCore-SystemInfo/     # System monitoring
```

### 🐛 Bug Fixes

- Fixed LED error indicator not animating when system initialization fails
- Fixed WebUI schema endpoint failing with large payloads (>40KB)
- Fixed component loop not running in ERROR state
- Fixed chunked transfer encoding for AsyncWebServer responses

### 📝 Documentation

- Comprehensive README for each component
- Example applications demonstrating usage patterns
- API documentation in header files
- Architecture diagrams and design patterns

---

## Release Notes

This 1.0.0 release represents a complete, production-ready framework for ESP32 IoT applications. The modular architecture allows you to include only the components you need, keeping your binary size small and your code maintainable.

**Upgrade Path**: This is the first stable release. Future versions will maintain backward compatibility within the 1.x series.

**Breaking Changes**: None (initial release)

[1.0.0]: https://github.com/JN0V/DomoticsCore/releases/tag/v1.0.0
