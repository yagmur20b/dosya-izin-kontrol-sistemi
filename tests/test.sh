#!/bin/sh
# Kullanim: sh tests/test.sh ./dosya_izin
# Gecici klasorde calisir, projedeki diske ve gunluklere dokunmaz.
P=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT
cd "$D" || exit 1
hata=0

sonuc() {  # sonuc <aciklama> <0 ise basarili>
    if [ "$2" -eq 0 ]; then echo "  gecti  $1"; else echo "  KALDI  $1"; hata=1; fi
}
var() { grep -qF -- "$2" "$1"; sonuc "$3" $?; }

"$P" --demo > demo.txt; sonuc "demo calisir" $?
[ "$(grep -c 'ERISIM REDDEDILDI' demo.txt)" -eq 11 ]; sonuc "demo: 11 erisim reddedilir" $?
var demo.txt 'inode 0  rapor.txt     17 B' "demo: rapor.txt 17 bayt olur"

i=0; kotu=0
while [ $i -lt 20 ]; do
    "$P" --fork > fork.txt || kotu=1
    grep -q 'Ortak sayac: 16 ' fork.txt || kotu=1
    grep -q 'toplam 16 islem' fork.txt || kotu=1
    grep -q 'en cok acik oturum: 2 ' fork.txt || kotu=1
    [ "$(grep -c 'normal bitti' fork.txt)" -eq 4 ] || kotu=1
    i=$((i + 1))
done
sonuc "fork, mutex, semafor, pipe: 20 calistirma" $kotu

"$P" --thread > t.txt; sonuc "thread calisir" $?
var t.txt 'dolu blok: 12, superblock' "thread: 12 dolu blok bulunur"
"$P" --sinyal > s.txt; sonuc "sinyal calisir" $?
var s.txt 'SIGUSR1 alindi' "sinyal: SIGUSR1 yakalanir"
var s.txt 'normal bitti (kod 0)' "sinyal: SIGTERM ile duzgun kapanir"
var s.txt 'sinyal 9 ile olduruldu' "sinyal: SIGKILL yakalanamaz"
"$P" --zamanla > z.txt; sonuc "zamanlama calisir" $?
var z.txt 'yanit 5.75, bekleme 5.75, donus 10.25' "FCFS ortalamalari"
var z.txt 'yanit 2.00, bekleme 7.25, donus 11.75' "Round Robin ortalamalari"
"$P" --kilitlenme > k.txt; sonuc "kilitlenme calisir" $?
[ "$(grep -c 'KILITLENME$' k.txt)" -eq 2 ]; sonuc "kilitlenme: iki thread de takilir" $?
[ "$(grep -c 'iki kilidi de aldi' k.txt)" -eq 2 ]; sonuc "kilitlenme: sirali kilit cozer" $?

rm -f ./*.log
printf 'ahmet\nyanlis\nyok\nx\nroot\nahmet123\n' | "$P" > g.txt; [ $? -eq 1 ]
sonuc "giris: 3 hatali denemede kapanir" $?
[ "$(grep -c 'islem=login' basarisiz_erisimler.log)" -eq 3 ]; sonuc "giris: hatalar gunluge yazilir" $?

printf 'ahmet\nahmet123\nn\nyeni.txt\n4\nyeni.txt\nmerhaba\n1\nayse\nayse123\n3\nyeni.txt\n0\n' | "$P" > m.txt
sonuc "menu: kullanici degistirilir" $?
var m.txt '[ayse] yeni.txt -> icerik: "merhaba"' "menu: degisiklik diger oturumda gorunur"
[ "$(grep -o 'oturum sureci: pid [0-9]*' m.txt | sort -u | wc -l)" -eq 2 ]
sonuc "menu: her oturum ayri surectir" $?
printf 'mehmet\nmehmet123\n3\nyeni.txt\n0\n' | "$P" > r.txt
var r.txt 'icerik: "merhaba"' "menu: degisiklik kalicidir"
"$P" --yok 2>/dev/null; [ $? -eq 2 ]; sonuc "bilinmeyen secenek reddedilir" $?

[ $hata -eq 0 ] && echo "TUM TESTLER GECTI" || echo "HATA VAR"
exit $hata
