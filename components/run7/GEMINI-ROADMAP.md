# Run7 × Gemini Yol Haritası — tamamı ücretsiz

Hedef: Run7'nin Gemini entegrasyonunu, ücretli katmana hiç geçmeden
tam potansiyeliyle kullanmak. Bu belge kod denetimine ve güncel
(Aralık 2026) Gemini free tier gerçeklerine dayanır.

## Mevcut durum (kod denetimi)

Zaten doğru olanlar:

- SSE streaming (`gemini.c`: `streamGenerateContent?alt=sse`, olaylara
  kesme hazır).
- 429 ayrıştırması: günlük kota ile dakikalık kota ayırt ediliyor
  (`quotaId` içinde `PerDay`), sıradaki modele düşme ve Pacific
  gece yarısı reset farkındalığı var.
- Web araştırması ücretsiz MCP sağlayıcılarından (Parallel, Exa;
  Jina opsiyonel), kaynak listeleme ve "ne gönderiliyor" kartı mevcut.
- Danger kartları, workflow/workspace, jobs, browser-share gibi
  yerel sistemler olgun.

Eksikler (öncelik bu sırayla):

1. **`thoughtSignature` siliniyor** (`gemini.c:468`).
   Gemini 3 serisi thinking modelleri, çok turlu function-calling
   sürekliliği için bu imzaların part'larla birlikte geri gönderilmesini
   ister; silmek özellikle tool döngülerinde kaliteyi düşürür ve
   bazı zincirlerde hataya yol açar. İmza alanları aynen yansıtılmalı.
2. **Paralel function call'lar sıralı çalışıyor.** Çağrılar bir diziye
   toplanıp `call_index` ile tek tek koşuluyor; bağımsız çağrılar
   thread'lerle eşzamanlı koşulabilir.
3. **`usage_metadata` hiç okunmuyor.** Token kullanımı, cache hit'i ve
   model başına kota tüketimi görünmez; bütçelendirme yapılamıyor.
4. **Sohbet geçmişi sıkıştırmasız büyüyor.** Uzun oturumlarda bağlam
   şişiyor; TPM (dakikada 250k token) ve bağlam sınırına dayanılır.
5. **Model listesinde Flash yok.** Liste: `gemini-3.5-flash-lite`,
   `gemma-4-26b-a4b-it`, `gemma-4-31b-it`. En zor sorular için
   3.8 Flash'ın 20/günlük hakkı kullanılmıyor.

## Free tier gerçekleri (Aralık 2026, AI Studio okumaları)

Sayılar proje bazlıdır, Google garanti etmez; kesin değerler AI
Studio'daki rate-limit sayfasındandır. Genel tablo:

| Model | RPM | Günde istek | Rol |
|---|---|---|---|
| `gemini-3.8-flash` (ve 3.6/3 Flash) | 5 | 20 | En zor tek atımlık sorular |
| `gemini-3.5-flash-lite` / `3.1-flash-lite` | 15 | 500 | Ana iş gücü, tool döngüleri |
| `gemma-4-26b/31b-it` | 30 | 14.400 | Hacim işleri: özet, sınıflandırma, sıkıştırma |
| `gemini-embedding-2` | 100 | 1.000 | RAG gömme |
| Gemma 4 (diğerleri) | 30 | 14.400 | — |

- Günlük sayaç **Pacific gece yarısı** sıfırlanır; kota **proje**
  bazlıdır (ikinci key aynı proje içinde kota eklemez).
- **Grounding with Google Search:** Gemini 3+ modellerde free tier'da
  **yok** (paid'de ayda 5.000 bedava sorgu, sonra $14/1000 sorgu).
  2.5 Flash / Flash-Lite üzerinde günde 500 bedava (paylaşımlı) var —
  grounding gerekiyorsa yol bu modellerden geçmeli.
- **Implicit context cache:** 2.5+ modellerde otomatik; prefix
  ≥2048–4096 token ise hit şansı artar, cached tokenlar TPM'e
  indirimli sayılır. Explicit cache free tier'da yok.
- **Code Execution** (sunucu tarafı Python sandbox): ek ücret yok,
  token üzerinden; pandas/sklearn/matplotlib vb. hazır.
- **Structured Output** (JSON Schema): token üzerinden free;
  function calling ile birlikte de kullanılabilir (Gemini 3).
- **URL Context / File Search:** token üzerinden free katmanda var.
- Free tier istekleri Google'ın ürün iyileştirmesinde kullanılıyor;
  hassas içerikte bunu hesaba kat (mevcut "ne gönderiliyor" kartı
  zaten bu yüzden yerinde).

---

## P0 — Hemen, ücretsiz, yüksek etki

### P0-1. thoughtSignature'ları yansıt (`gemini.c`)
- `json_object_remove_member(..., "thoughtSignature")` satırını kaldır;
  function-call part'larını bir sonraki istekte aynen geri gönder.
- Gerekirse eski modeli (Gemma) reddederse model bazlı düşürme yap ama
  varsayılan yansıtmak olsun.
- Kazanç: Gemini 3 tool zincirlerinde süreklilik ve doğruluk.
  Risk: düşük.

### P0-2. Üç kademeli model yönlendirmesi
Görev tipine göre model seçimi (config'den ayarlanır):

- **Gemma 4 (14.400/gün):** sohbet sıkıştırma özetleri, sınıflandırma,
  niyet tahmini, taslak cevap hazırlama, tool sonuç özetleme.
- **Flash-Lite (500/gün):** asıl sohbet ve tool döngüleri, son cevap.
- **3.8 Flash (20/gün):** yalnızca kullanıcı açıkça isterse veya
  Flash-Lite iki kez yetersiz kalırsa ("zor soru" yolu).

Kazanç: günlük etkin kapasite ~25 katına çıkar; Flash hakkı
gerçekten zor anlara saklanır. Risk: Gemma'nın tool-calling kalitesi
daha zayıf; yönlendirme Gemma'ya asıl cevabı yazdırmamalı, sadece
ön/arka işleri vermeli.

### P0-3. Kota ve token sayacı + `tool kota` paneli
- Her cevapta `usage_metadata` (prompt/candidate/thinking/cached
  tokenları) okunup modele göre günlük sayaçlara işlenir.
- `tool kota` çıktısı: model başına bugün kullanılan/kalan istek ve
  token, Pacific reset'e kalan süre.
- 429'lardan öğrenilen sayaçlar (P0-2 yönlendirmesini besler):
  günlük kota dolan model gün boyu listeden düşer (zaten kısmen
  var; sayaçla birleştir).
Kazanç: kota duvarına sürpriz yok; hangi işin ne yediği görünür.

### P0-4. Sohbet sıkıştırma (bağlam bütçesi)
- Tur sayısı/token eşiği aşılınca eski turlar Gemma 4 ile özetlenir,
  özet sistem önekine eklenir; son N tur aynen kalır.
- Özet, implicit cache prefix'inin sabit parçası olur (P1-2 ile birlikte).
Kazanç: uzun oturumlarda TPM duvarına dayanma kalkar, her tur daha
ucuz ve hızlı olur.

### P0-5. Paralel tool çağrılarını paralel koş
- Bir turda gelen bağımsız function call'lar (dosya okuma, listeleme,
  arama gibi yan etkisizler) thread havuzuyla eşzamanlı koşulur;
  yazan/yarışan işler sıralı kalır.
- Kazanç: çok araçlı turlarda gecikme en uzun tek işe iner.

### P0-6. 429'da Retry-After + jitter'lı backoff
- Dakikalık kota (RPM/TPM) dolduğunda modeli hemen değiştirme yerine
  `Retry-After`/tahmini pencere kadar kısa beklemeyle aynı modelde
  ısrar etme seçeneği; günlük kota dolduysa anında alt kademeye düş.
- Kazanç: anlık dalgalanmalarda model kalitesi korunur, gereksiz
  kademe düşüşü azalır.

## P1 — Bir sonraki dalga

### P1-1. Structured Output ile güvenilir çıkarım
- Workflow tarifi, komut argümanı, kategori seçimi gibi yerlerde
  `responseMimeType: application/json` + JSON Schema kullan;
  parse hataları ve retry turları biter. Token bedava.

### P1-2. Implicit-cache dostu istek düzeni
- Sistem promptu + tool şemaları + proje bağlamı **sabit ve başta**,
  değişken içerik (kullanıcı sorusu, tool sonuçları) sonda.
- `cachedContentTokenCount` ölçülür ve `tool kota`'da gösterilir;
  oturum içi hit oranı izlenir.

### P1-3. Ekran bölgesinden vision sorusu
- Spectacle ile bölge seç → görsel `inlineData` olarak Gemini'ye
  ("bu hata ne diyor?"). OCR'ın yanına vision ikilisi: önce OCR,
  yetersizse vision (token tasarrufu).
- Panodaki görseller ve dosya görselleri de aynı yoldan.

### P1-4. Grounding'i 2.5 Flash-Lite üzerinden bedava katman olarak ekle
- `google_search` aracını `gemini-2.5-flash-lite` ile küçük bir
  araştırma isteği olarak kullan (500/gün paylaşımlı bedava).
- Mevcut MCP sağlayıcılarına yedek; özellikle "bugün/yakın tarih"
  sorularında Google dizini kalitesi.
- Dikkat: aynı istekte function calling ile birleştirilemez;
  ayrı, tek amaçlı çağrı olarak yaz.

### P1-5. Built-in Code Execution
- Veri işleri (CSV/log/JSON analizi, grafik) için `code_execution`
  aracını etkinleştir: sunucu sandbox'ında pandas/sklearn/matplotlib.
- Yerel araçlarla yarışmaz; yerel dosya gerektiren işler yerelde
  kalır, salt hesaplama/görselleştirme sunucuya gider.
- Çıktı görselleri (matplotlib PNG) arayüzde gösterilir.

### P1-6. Tool sonuç sıkıştırma
- Büyük tool çıktıları (uzun loglar, dosya içerikleri) modele ham
  gitmeden Gemma ile özetlenir/kırpılır; kritik satırlar (hata,
  stack trace) aynen korunur.
- TPM baskısını ve tur maliyetini düşürür.

### P1-7. Gömme ile RAG seçeneği (Gemini Embedding 2, 1000/gün)
- `local-ask` / `semantic-find` için Ollama'ya ek backend:
  artımlı indeks (değişen dosyalar yeniden gömülür), günde ~1000
  paragraf bütçesi bilinçli kullanılır.
- Hibrit: önce bedava BM25 (yerel), adayları gömme ile yeniden sırala.

## P2 — Sonraki

- **URL Context** built-in: tek istekte sayfa okuma (MCP read_url'e alternatif).
- **Çevrimdışı kuyruk:** kota dolduğunda soruyu sakla; Pacific
  gece yarısında otomatik gönder + bildirim. (Yarım kalan işler
  zaten jobs sisteminde; sohbet sorusu için de.)
- **Cevap üzerinde işlemler:** kopyala, dosyaya kaydet, "devam et",
  yeniden üret, son mesajı düzenle.
- **Ses:** Gemini 3.5 Transcribe (free) ile dikte; 3.8 Flash TTS
  (free) ile cevap okuma. Push-to-talk, kota küçük ama yeterli.
- **İstatistik:** `tool istatistik` — model/tur/token/kota geçmişi;
  hangi işin ne yediğini görmek için (P0-3'ün kalıcı hâli).
- **Proje bağlam dosyası:** klasör başına `.run7-context.md` varsa
  prefix'e alınır, cache'lenir.

## Önerilen sıra

1. **Dalga 1 (P0-1, P0-2, P0-3):** imza düzeltmesi + üç kademe
   yönlendirme + kota sayacı. En büyük kazanç, en küçük risk.
2. **Dalga 2 (P0-4, P0-5, P0-6, P1-1, P1-2):** sıkıştırma, paralellik,
   backoff, structured output, cache düzeni.
3. **Dalga 3 (P1-3..P1-7):** vision, grounding-lite, code execution,
   RAG. Her biri ayrı config anahtarıyla kapatılabilir olmalı.

## Notlar

- Free tier sayıları garanti değil, proje bazlı değişir; kesin
  değerler AI Studio rate-limit sayfasından okunmalı. Kod, sayıları
  sabit gömmemeli; 429'lardan öğrenmeli (mevcut yaklaşım doğru).
- Grounding'i 3.x modellerde açma — free tier'da kapalı, istekler
  hatayla döner. Yolu P1-4'teki gibi 2.5-Lite'tan kur.
- Code Execution ve grounding sonuçları da token sayar; kota
  sayacı (P0-3) bunları da kapsamalı.
- Gizlilik: free tier'da girdiler ürün iyileştirmesinde kullanılabilir.
  Mevcut "ne gönderiliyor" kartı ve hassas dosya yasağı korunmalı;
  vision/code-exec gönderimleri de aynı karttan geçmeli.
