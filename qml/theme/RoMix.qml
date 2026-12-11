pragma Singleton
import QtQuick

// Uygulamaya özgü renk karışım oranları ve ölçüler. RoTokens (Ro-Theme'den üretilir, elle
// düzenlenmez) bu değerleri içermediğinden tek yerde burada toplanır; sayfa ve bileşenlerde
// sabit sayı yerine bu adlar kullanılır.
QtObject {
    // İkincil metin: zemin ile metin renginin karışımı (okunur ama baskın değil).
    readonly property real mixSecondaryText: 0.72
    // Anlamsal/vurgu rengi zemine hafifçe karıştırılan etiket, not ve rozet yüzeyi.
    readonly property real mixTint: 0.16
    // Biraz daha belirgin vurgu yüzeyi (geçmiş girdileri).
    readonly property real mixTintStrong: 0.18
    // Halka ilerleme izinin saydamlığı.
    readonly property real ringTrackAlpha: 0.15
    // Halka ilerleme çizgi kalınlığı, Kirigami.Units.gridUnit oranı.
    readonly property real ringLineRatio: 0.28
}
