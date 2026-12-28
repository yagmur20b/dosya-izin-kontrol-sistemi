# Çoklu Kullanıcı Dosya Erişim ve İzin Kontrol Sistemi

Linux dosya izin modelini (Owner / Group / Others için rwx) sanal kullanıcılar ve
sanal dosyalar üzerinde C ile simüle eden komut satırı uygulaması.

## Derleme ve çalıştırma

```bash
make             # derle
make run         # parola ile giriş ve etkileşimli menü
make demo        # 16 erişim senaryosu ile chmod/chown denemeleri
make fork        # süreçler, mutex, semafor ve pipe
make thread      # diski 4 thread ile tarama
make sinyal      # SIGUSR1, SIGTERM ve SIGKILL
make zamanla     # FCFS ve Round Robin karşılaştırması
make kilitlenme  # deadlock ve çözümü
make test        # tüm otomatik testler
make clean       # derlenen dosyayı, günlükleri ve sanal diski sil
```

Elle derlemek için: `gcc -Wall -Wextra -pthread -o dosya_izin src/*.c`

`demo`, `zamanla` ve menü dışındaki modlar Linux veya macOS ister. Windows'ta WSL kullanın.

## Giriş bilgileri

Bunlar yalnızca simülasyon için demo parolalarıdır.

| Kullanıcı | Parola |
| --- | --- |
| ahmet | `ahmet123` |
| ayse | `ayse123` |
| mehmet | `mehmet123` |
| root | `root123` |

Kodda parolanın kendisi değil, kullanıcı adıyla birlikte alınmış SHA-256 özeti durur.
Üç hatalı denemede program kapanır, her deneme günlüğe yazılır.

## Özellikler

- 4 sanal kullanıcı (ahmet, ayse, mehmet, root) ve 6 sanal dosya
- Her dosyada Owner, Group, Others için rwx izinleri (sekizlik, ör. 0640)
- Okuma, yazma, çalıştırma taleplerinde yetki denetimi
- `chmod` benzeri izin değiştirme (yalnızca sahip veya root); sekizlik (`754`) veya sembolik (`u+x,g-w,o=r`, kim belirtilmezse `a`)
- `chown` benzeri sahip/grup değiştirme (sahibi yalnızca root; dosya sahibi grubu yalnızca üyesi olduğu gruba çevirebilir)
- Tüm erişim denemeleri `erisim.log`, reddedilenler ayrıca `basarisiz_erisimler.log` dosyasına yazılır
- Dosya oluşturma (sahibi oluşturan, izin `0644`) ve silme (yalnızca sahip veya root)
- Menüde yapılan değişiklikler `sanal_disk.img` dosyasında saklanır; `--demo` her zaman örnek veriyle başlar ve diske dokunmaz
- Parola ile giriş; menüde her oturum ayrı bir süreçte çalışır
- Çok süreçli mod: her kullanıcı `fork()` ile açılan ayrı bir süreçtir; diski mutex, oturum sayısını semafor denetler

## Dosya sistemi yapısı

Disk bellekte simüle edilir: 16 baytlık 128 veri bloğu ve 20 inode.

| Yapı | Görevi |
| --- | --- |
| `Superblock` | Blok boyutu, toplam ve boş blok/inode sayısı |
| `Inode` | Sahip, grup, izin, boyut, değiştirilme zamanı, blok numaraları |
| `DizinGirdisi` | Dosya adını inode numarasına bağlar |
| Veri blokları | Dosya içeriği (dosya başına en çok 16 blok, 255 karakter) |

Tek bir düz dizin vardır; alt dizin, dizin izinleri ve dolaylı blok yoktur.
Kullanıcılar koda sabit yazılıdır, yalnızca dosyalar kalıcıdır.

## Yetki denetimi

Linux'taki gibi yalnızca ilk eşleşen kategori geçerlidir:

1. Kullanıcı root ise okuma/yazma serbest; çalıştırma için dosyada en az bir x biti gerekir.
2. Kullanıcı dosyanın sahibiyse Owner bitleri.
3. Değilse ve dosyanın grubu kullanıcının gruplarındaysa Group bitleri.
4. Değilse Others bitleri.

Bit değerleri: r = 4, w = 2, x = 1.

## İşletim sistemi konuları

| Konu | Komut | Projedeki yeri |
| --- | --- | --- |
| Süreç (`fork`, `waitpid`) | `make fork`, `make run` | Her kullanıcı ve her menü oturumu ayrı süreçtir |
| Paylaşımlı bellek (`mmap`) | `make fork`, `make run` | Sanal diski tüm süreçler ortak görür |
| Mutex | `make fork`, `make thread` | Ortak veriye aynı anda tek süreç/thread erişir |
| Semafor | `make fork` | Aynı anda en çok 2 kullanıcı oturum açar |
| Pipe | `make fork` | Çocuk süreç başarılı/reddedilen sayısını ana sürece yollar |
| Thread (`pthread_create`) | `make thread` | 4 thread diskin dolu bloklarını sayar, superblock ile karşılaştırır |
| Sinyal (`kill`, `sigaction`) | `make sinyal` | SIGUSR1 durum sorar, SIGTERM düzgün kapatır, SIGKILL yakalanamaz |
| CPU zamanlama | `make zamanla` | Aynı 4 iş FCFS ve Round Robin (dilim 2) ile sıralanır |
| Kilitlenme (deadlock) | `make kilitlenme` | Ters sırada alınan iki kilit takılır, aynı sırada alınınca çözülür |

`make fork` çıktısındaki sıra her çalıştırmada değişebilir. Demolar örnek veriyle başlar ve `sanal_disk.img` dosyasına dokunmaz.
Kilitlenme demosunda beklemeye süre sınırı konmuştur. Sınır olmasa thread'ler sonsuza dek beklerdi.

## Kod yapısı

`src/dosya_izin_sistemi.c` ana programdır. `src/os_demolari.c` sinyal, zamanlama ve kilitlenmeyi, `src/parola.c` SHA-256 parola denetimini içerir.

Ana programın bölümleri:

| Bölüm | Fonksiyonlar |
| --- | --- |
| Veri yapıları | `Disk`, `Kullanici`, `Superblock`, `Inode`, `DizinGirdisi` |
| Dosya sistemi | `blok_ayir()`, `blok_birak()`, `inode_yaz()`, `inode_oku()`, `disk_bilgisi()` |
| Dosya işlemleri | `create_file()`, `read_file()`, `write_file()`, `execute_file()`, `delete_file()`, `list_files()` |
| Kalıcı kayıt | `disk_kaydet()`, `disk_yukle()`, `disk_dogrula()` |
| Yetki denetimi | `yetki_kontrol()`, `erisim()`, `chmod_sim()`, `chown_sim()` |
| Çok süreçli mod | `fork_demo()`, `kullanici_sureci()`, `oturum_degistir()`, `adim_calistir()` |
| Thread | `thread_demo()`, `blok_tara()` |
| Giriş ve oturum | `giris_yap()`, `parola_oku()`, `oturum_sureci()`, `oturum()` |
| Günlükleme | `logla()`, `log_goster()` |
| Arayüz | `menu()`, `demo()`, `ornek_veri()` |

## Katkı

1. `main` dalından kendi dalını aç: `git checkout -b ozellik/<kisa-ad>`
2. Değişikliği yap, `make test` ile çalıştığını doğrula (derleme uyarısız olmalı).
3. Dalı gönder ve Pull Request aç; inceleme sonrası `main`'e birleştirilir.

## Geliştirme fikirleri

- Kullanıcı ekleme, parola değiştirme ve kullanıcı tablosunu dosyaya kaydetmek
- Menüde aynı anda birden fazla kullanıcı oturumu
