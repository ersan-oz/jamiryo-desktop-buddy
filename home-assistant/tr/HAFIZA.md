# Jamiryo’nun ev hafızası

1.2.64 • Home Assistant ile kişiye ve eve göre ayrılan metin notları

## Kişiler

Jamiryo Voice 1.1 ve üzeriyle Home Assistant yöneticileri **Jamiryo → Kişiler** ekranından ses profillerini yönetebilir. Kurulu bir panoya bu görünümü eklemek için [görünüm dosyasını](../jamiryo_people_view.yaml) kullan. Sadece bu görünümü `views` dizisine ekle ve mevcut görünümleri koru. Özel kartı Jamiryo Voice kendisi sunar. Güncelleme yaparken bileşen klasörünü JS dosyasıyla birlikte kopyala, Home Assistant Core’u yeniden başlat ve tarayıcıyı yenile.

- **Yeni kişi ekle** düğmesine bas. Ev profilini seç, takma adı gir ve kayıt olacak kişi kendi onayını versin. Kaydı başlatıp aşağıdaki konuşma adımlarını uygula. Kalan süre ve örnek sayısı ekranda görünür.
- **Hafızayı görüntüle** aktif anıları ve arşivi açar. Ana sayı arşivi ve otomatik kayıt ayarını içermez. Gerektiğinde **Yenile** ile listeyi güncelle.
- **Düzenle** takma adı değiştirir. Ses örüntüsü ve not listesi aynı kişiye bağlı kalır. **Ses profilini kaldır** ayrı onay gerektirir. İlgili not listesi silinmez.
- Yüz ve ses eşleştirmesi için Jamiryo Voice 1.2.0 ve robot yazılımı 1.2.64 gerekir.

### Yüzü aynı kişiye bağlamak

1. Yüzün robotta kayıtlı değilse Jamiryo’ya “Benim adım …, yüzümü kaydet” de. Tek başına kameraya bak ve kaydın tamamlandığını duyana kadar bekle. Mevcut kaydı tekrarlama. Robot en çok beş yüz tutar.
2. **Jamiryo → Kişiler → Yüzü bağla** düğmesini kendi ses profilinde aç. Onay kutusunu işaretle ve **Eşleştirmeyi başlat** düğmesine bas.
3. 90 saniye içinde robotun 30–50 cm karşısında, iyi ışıkta, kameraya doğrudan bakarak 4–5 saniye konuş. Sesli cevap bekleme. Paneldeki sonucu takip et. Sesin seçtiğin profille, yüzün aynı konuşmada en az iki tutarlı kareyle eşleşmeli.
4. **Ses ve yüz bağlı** yazınca “Jamiryo, sesim ve yüzüm aynı kişiyle eşleşiyor mu?” diye sor. **Yenile** düğmesi son 90 saniyede o profille yapılan son eşleşmenin yöntemini gösterir.
5. **Yüz bağlantısını kaldır** yalnızca ilişkiyi siler. Robotun yüz kaydını veya ev sunucusunun adresini değiştirirsen eski bağlantıyı kaldırıp yeniden eşleştir. Profili yeniden adlandırmak bağlantıyı bozmaz.

Yüz şablonu ve görüntü bu işlem için robottan çıkmaz. Home Assistant, yerel eşleştirmeden gelen eve özel tanımlayıcıyı ses profiline ekler. Bağlantı varken robot konuşma sırasında gördüğü kayıtlı yüzün tanımlayıcısını yerel ses kontrolüyle birlikte gönderebilir. Eşleştirme ortamında yalnızca kaydı yapan kişi olmalı. Bu özellik dudak takibi veya canlılık testi yapmaz. Tek başına yüz eşleşmesi notları açmaz. Yüz net değilse ses tanıma tek başına çalışabilir. Çelişen tanıma veya birden fazla yüz saptanırsa ilgili konuşmada kişisel hafıza açılmaz. Yüz kaydı, ses kaydı ve kişisel notlar ayrı ayrı yönetilir.

## Entegrasyon ayarlarından ilk ses profilini oluşturmak

1. Home Assistant’ta **Ayarlar → Cihazlar ve hizmetler → Jamiryo Voice → Yapılandır** bölümünü aç. İngilizce arayüzde son düğme **Configure** olarak görünür.
2. **Kayıt başlat** seçeneğini ve Jamiryo’daki ev numarasını seç. Takma adını gir. Kendi sesin için onay kutusunu işaretleyip formu gönder. Başka bir kişi kendi rızasıyla aynı işlemi tekrarlamalı.
3. TV ve müziği kapat. 150 saniye içinde normal sesinle 4–5 saniyelik üç farklı cümle kur. Aralarında iki saniye dur. Örneğin “Bugün hava çok güzel, biraz yürüyüş yapacağım” diyebilirsin. Özel bilgi verme.
4. **Yapılandır** ekranını yeniden açıp durumu kontrol et. Sayaç üçe ulaşmadıysa yeni bir cümle söyle. Kayıt tamamlandığında normal konuşmaya geç. İlk eşleşmeden sonra **Yapılacaklar** bölümünde yeni liste oluşur. Takma adınla hangi listenin eşleştiğini **Yapılandır** ekranında görebilirsin.

Önceki ortak liste, eski sürümden kalan notları tutar. Jamiryo bu notları bir kişiye otomatik atamaz. Yeni kişisel listeye aktarmak istediğin bilgiyi yeniden söyle.

## Otomatik kayıt

Jamiryo kayıtlı sesini tanırsa doğrudan sohbet sırasında kendin hakkında verdiğin kalıcı bir bilgiyi kendi listene kaydedebilir. “Bunu hatırla” demen ya da kayıt için ayrıca onay vermen gerekmez.

1. Gerçek bir tercihini söyle. Örneğin “Jamiryo, ben çayımı hep açık içerim.”
2. Home Assistant’ta **Yapılacaklar** bölümünde kişisel listeni aç. Notun kaydolduğunu buradan doğrulayabilirsin. Otomatik kaydın ardından Jamiryo normal sohbeti sürdürür.
3. Daha sonra “Notlarımdan bak, çayımı nasıl içiyorum?” diye sor. Bir tercihin değiştiğinde güncel halini söyle.

**Silme için onay gerekir.** Örneğin “Çay tercihimi unut” de. Jamiryo doğru notu okuyup soruyu bitirdikten sonra 20 saniye içinde “Evet Jamiryo sil” de. İki cümlenin de aynı profille eşleşmesi gerekir. Sessizlik ve tek başına “evet” yeterli değildir.

## Notları yönetmek

- **Duraklatma** için “Öğrenme önerilerini duraklat” satırını işaretle. Bu satırı silme. Bu ayar kişisel listendeki otomatik kaydı durdurur. Tekrar açmak için işareti kaldır. “Bunu hatırla” gibi doğrudan kayıt istekleri çalışmaya devam eder.
- **Arşivleme** için notu işaretle. Arşivdeki bir not yeni arama sonuçlarında gösterilmez. İşareti kaldırınca geri gelir.
- **Düzeltme** için satıra dokun ve yalnızca başlık metnini değiştir. Açıklamadaki teknik kimliği koru. Yeni notları Jamiryo üzerinden oluştur.
- **Silme** için “Kahve tercihimi unut” de. Doğru notu tekrarladığında **“Evet, sil”** diye onayla. Listeden de tek tek silebilirsin. Arşivlemek kaydı silmez.
- **Bağlantı sorunu** olursa notun listede olduğunu kontrol et. Sunucuya erişilemediğinde başka bir evin notları kullanılmaz. Bir notu panelde değiştirmek, sürmekte olan konuşmadaki önceki sözleri hemen silmez.

## Başka bir evde

1. Jamiryo’nun kurulum ağında yeni bir ev profili seç. O evin Wi-Fi bilgilerini, Gemini anahtarını, Home Assistant adresini ve erişim anahtarını gir. Profili kaydet ve Jamiryo’nun yeniden bağlanmasını bekle.
2. Yeni sunucuya [jamiryo_voice](../custom_components/jamiryo_voice/manifest.json) klasörünü modeliyle birlikte `/config/custom_components/jamiryo_voice` konumuna kopyala. Home Assistant Core’u yeniden başlat. **Ayarlar → Cihazlar ve hizmetler → Entegrasyon ekle → Jamiryo Voice** yoluyla etkinleştir. Bu kurulum Home Assistant 2026.6.4 ile hazırlanmıştır. Robotun bağlandığı hesabın yönetici yetkisi olması gerekir.
3. Her kişi yukarıdaki adımları izleyerek sesini tanıtsın. Jamiryo ilk eşleşmede [yerel yapılacaklar listesini](https://www.home-assistant.io/integrations/local_todo/) oluşturur. Ad biçimi `Jamiryo Hafiza <ev> Ses <numara>` şeklindedir. Listeyi yeniden adlandırma. Eski sunucunun profil ve notları taşınmaz.
4. **Profil kaldır** sayısal ses profilini siler. Not listesi ayrı kalır. Yeni profil eski notları devralmaz. Eski notlar için Home Assistant’taki ilgili listeyi ayrıca yönet.

**Pano isteğe bağlıdır.** Yeni bir Jamiryo panosu için [mesaj paneli kurulumunu](README.md) izle. Mevcut panoyu korumak için düzenleme modunda “Hafıza” adlı bir görünüm ekle. **Kart ekle → Elle** seçeneğine [hafıza kartının](../jamiryo_memory_card.yaml) içeriğini yapıştır. Önizlemeyi kontrol edip kaydet. Pano o sunucuda bulunan Jamiryo listelerini gösterebilir. [Liste kartı](https://www.home-assistant.io/dashboards/todo-list/) için özel eklenti gerekmez.

## Sınırlar ve gizlilik

- Her liste en fazla 256 not tutar. Arşivlenenler de sayılır. Bir not en fazla 191 UTF-8 baytıdır. Türkçe harfler birden çok bayt tutabilir.
- Jamiryo’nun not listesinde kısa metinler saklanır. Sesli soruyu işleyen Gemini, arama sonuçlarını da görebilir. Notlar Home Assistant’ta listeye erişebilen kişilere açıktır. Şifre, erişim anahtarı, sağlık veya finans bilgisi kaydetme.
- Jamiryo’ya TV, Reels, reklam, arka plan konuşmaları ve hassas bilgileri kaydetmemesi söylenir. Bu filtre ve ses eşleştirmesi yanılabilir. Kendi sesinin kaydı da eşleşebilir. Gerektiğinde otomatik kaydı duraklat. Herkese kendi profilinde bu özelliğin açık olduğunu bildir.
- Yüz profilleri cihazda kalır. Yüz eşleşmesi veya isim söylemek kişisel notları açmaz. Ses eşleşmesi belirsizse kişisel notlara erişim kapalı kalır. Birden fazla kişi aynı anda konuştuğunda veya kısa cevaplarda eşleşme hatalı olabilir.
- [Resemblyzer 0.1.4](https://pypi.org/project/Resemblyzer/0.1.4/) modelinin ağırlıkları yerel NumPy hesaplamasında kullanılır. Entegrasyon sayısal profili ve takma adı Home Assistant’ta tutar. Ses dosyası yazmaz. Profil yedeklere girebilir. Normal sohbette Gemini kullanılmaya devam eder. Robot, yerel kayıt modunu aldığında örneği Gemini’ye göndermez. Ev ağı HTTP kullanıyorsa ağ trafiği şifrelenmez. Yalnızca güvenilir ağda kullan.
