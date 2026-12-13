# Çoklu Kullanıcı Dosya Erişim ve İzin Kontrol Sistemi

Linux dosya izin modelini (Owner / Group / Others için rwx) sanal kullanıcılar ve
sanal dosyalar üzerinde C ile simüle eden komut satırı uygulaması.

## Derleme ve çalıştırma

```bash
make          # derle
make demo     # 16 erişim senaryosu ile chmod/chown denemelerini çalıştır
make run      # etkileşimli menü
make clean    # derlenen dosyayı ve günlükleri sil
```

Elle derlemek için: `gcc -Wall -Wextra -o dosya_izin src/dosya_izin_sistemi.c`

## Özellikler

- 4 sanal kullanıcı (ahmet, ayse, mehmet, root) ve 6 sanal dosya
- Her dosyada Owner, Group, Others için rwx izinleri (sekizlik, ör. 0640)
- Okuma, yazma, çalıştırma taleplerinde yetki denetimi
- `chmod` benzeri izin değiştirme (yalnızca sahip veya root)
- `chown` benzeri sahip/grup değiştirme (sahibi yalnızca root; dosya sahibi grubu yalnızca üyesi olduğu gruba çevirebilir)
- Tüm erişim denemeleri `erisim.log`, reddedilenler ayrıca `basarisiz_erisimler.log` dosyasına yazılır

## Yetki denetimi

Linux'taki gibi yalnızca ilk eşleşen kategori geçerlidir:

1. Kullanıcı root ise okuma/yazma serbest; çalıştırma için dosyada en az bir x biti gerekir.
2. Kullanıcı dosyanın sahibiyse Owner bitleri.
3. Değilse ve dosyanın grubu kullanıcının gruplarındaysa Group bitleri.
4. Değilse Others bitleri.

Bit değerleri: r = 4, w = 2, x = 1.

## Kod yapısı

`src/dosya_izin_sistemi.c` tek dosyadır:

| Bölüm | Fonksiyonlar |
| --- | --- |
| Veri yapıları | `Kullanici`, `Dosya` |
| Yetki denetimi | `yetki_kontrol()`, `erisim()`, `chmod_sim()`, `chown_sim()` |
| Günlükleme | `logla()`, `log_goster()` |
| Arayüz | `menu()`, `demo()`, `ornek_veri()` |

## Katkı

1. `main` dalından kendi dalını aç: `git checkout -b ozellik/<kisa-ad>`
2. Değişikliği yap, `make demo` ile çalıştığını doğrula (derleme uyarısız olmalı).
3. Dalı gönder ve Pull Request aç; inceleme sonrası `main`'e birleştirilir.

## Geliştirme fikirleri

- Kullanıcı ve dosya tablolarını dosyaya kaydetmek
- Parola ile giriş
- `create`, `delete` komutları
- Her kullanıcı için ayrı süreç (`fork`)
