# Çok İş Parçacıklı Dağıtık Sohbet ve Dosya Sunucusu

Bu proje, POSIX kütüphaneleri kullanılarak geliştirilmiş çok iş parçacıklı bir sohbet ve dosya paylaşım sunucusudur.

## Özellikler

- Çok istemcili eşzamanlı bağlantı desteği
- Metin tabanlı sohbet özelliği
- Dosya paylaşım desteği
- Thread havuzu kullanımı
- Güvenli kaynak yönetimi

## Derleme

Projeyi derlemek için:

```bash
make
```

## Kullanım

### Sunucu Başlatma

```bash
./server <port>
```

### İstemci Başlatma

```bash
./client <sunucu_ip> <port>
```

## Gereksinimler

- GCC (GNU Compiler Collection)
- POSIX uyumlu işletim sistemi (Linux)
- pthread kütüphanesi

## Teknik Detaylar

- POSIX threads (pthread) kullanımı
- Socket programlama
- Semafor ve mutex kullanımı
- Dosya I/O işlemleri 