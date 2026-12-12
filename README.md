# mesarchrepo

Acer Predator ve Nitro dizüstü bilgisayarlar için **Linuwu-Sense** çekirdek sürücüsünü ve yerel **GTK4 / libadwaita** kontrol merkezini sunan kişisel **Arch Linux** (`x86_64`) `pacman` deposu.

> Arch Linux, CachyOS, EndeavourOS ve Manjaro ile uyumludur.

---

## Hızlı Kurulum (Quick Install)

### 1. Tek Satırda Depoyu Ekle

```bash
curl -fsSL https://raw.githubusercontent.com/mesflit/mesarchrepo/main/install-repo.sh | sudo bash
```

Ardından paketleri kur:

```bash
sudo pacman -S linuwu-sense-dkms linuwu-sense-gui
```

### 2. Tam Otomatik Kurulum (Depo + Kernel Headers + Paketler + Grup)

```bash
curl -fsSL https://raw.githubusercontent.com/mesflit/mesarchrepo/main/install-repo.sh | sudo bash -s -- --install-all
```

### Depoyu Kaldırma (Uninstall)

```bash
curl -fsSL https://raw.githubusercontent.com/mesflit/mesarchrepo/main/install-repo.sh | sudo bash -s -- --uninstall
```

---

## Manuel `/etc/pacman.conf` Kurulumu (Manual Setup)

`/etc/pacman.conf` dosyasının sonuna aşağıdaki bloğu ekleyin:

```ini
[mesarchrepo]
SigLevel = Optional TrustAll
Server = https://raw.githubusercontent.com/mesflit/mesarchrepo/main/$arch
```

Veritabanını güncelleyin:

```bash
sudo pacman -Sy
```

---

## Depodaki Paketler (Packages)

| Paket | Açıklama | Bağımlılıklar |
| :--- | :--- | :--- |
| `linuwu-sense-dkms` | Acer Predator / Nitro donanım kontrolü için [Linuwu-Sense](https://github.com/0x7375646F/Linuwu-Sense) DKMS çekirdek sürücüsü (`linuwu_sense` grubu, udev kuralları, `acer_wmi` kara liste, `linuwu-sense` CLI) | `dkms`, çalışan çekirdeğe uygun `*-headers` |
| `linuwu-sense-gui` | C + GTK4 + libadwaita ile yazılmış hafif, yerel kontrol merkezi ve denetlenmiş Polkit yardımcısı | `gtk4`, `libadwaita`, `hicolor-icon-theme` (opsiyonel: `linuwu-sense-dkms`, `polkit`) |

---

## Dağıtıma Göre Adım Adım Kurulum (Step-by-Step Setup)

DKMS sürücüsünün derlenebilmesi için **çalışan çekirdeğinizle eşleşen kernel headers** paketinin kurulu olması gerekir.

### 1. Kernel Headers Kurulumu

Hangi çekirdeği kullandığınızı görmek için:

```bash
uname -r
```

| Dağıtım / Çekirdek | Kurulacak Headers Paketi |
| :--- | :--- |
| Arch Linux / EndeavourOS (standart) | `sudo pacman -S linux-headers` |
| Arch Linux (LTS) | `sudo pacman -S linux-lts-headers` |
| Arch Linux (Zen) | `sudo pacman -S linux-zen-headers` |
| CachyOS (varsayılan) | `sudo pacman -S linux-cachyos-headers` |
| CachyOS (LTS) | `sudo pacman -S linux-cachyos-lts-headers` |
| Manjaro | `sudo pacman -S linux$(uname -r | awk -F. '{print $1$2}')-headers` |

### 2. Paketleri Kurma

```bash
sudo pacman -S linuwu-sense-dkms linuwu-sense-gui
```

### 3. Kullanıcıyı `linuwu_sense` Grubuna Ekleme

Şifre sormadan donanım ayarlarını değiştirebilmek için kullanıcınızı `linuwu_sense` grubuna ekleyin:

```bash
sudo usermod -aG linuwu_sense "$USER"
```

### 4. Yeniden Başlatma (Reboot)

`acer_wmi` kara listesinin, `linuwu_sense` çekirdek modülünün, `udev` izinlerinin ve grup üyeliğinin etkinleşmesi için sistemi yeniden başlatın:

```bash
sudo reboot
```

---

## `linuwu-sense-gui` Özellikleri (Features)

- **Termal Profiller (Thermal Profiles):** Quiet, Balanced, Performance ve Turbo modları arasında tek tıkla geçiş.
- **Fan Kontrolü (Fan Control):** Otomatik, Maksimum (Max) ve özel manuel CPU / GPU fan hız kontrolü.
- **4 Bölgeli Klavye RGB & Efektler (4-Zone RGB):** Bölge bazlı renk seçimi, parlaklık, hız ve dahili ışık efektleri.
- **Pil Sağlığı (Battery Care):** %80 şarj sınırlayıcı (Battery Limiter) ve Pil Kalibrasyonu (Battery Calibration).
- **Donanım Anahtarları (Hardware Toggles):** LCD Overdrive, USB Şarj (Power-Off USB Charging) ve Açılış Sesi (Boot Sound).
- **Canlı Telemetri (Live `hwmon` Telemetry):** Anlık CPU / GPU sıcaklıkları ve fan RPM değerleri.
- **Güvenli Polkit Yedeklemesi (Polkit Fallback):** Kullanıcı `linuwu_sense` grubunda değilse yazma işlemleri denetlenmiş `linuwu-sense-helper` + Polkit üzerinden güvenle yürütülür.
- **CLI Seçenekleri:**
  - `linuwu-sense-gui --demo` — Acer donanımı veya sürücü olmadan arayüzü önizleme/test modu.
  - `linuwu-sense-gui --apply-saved` — Kayıtlı ayarları arayüz açmadan başlangıçta uygular.
- **Dil Desteği:** Türkçe ve İngilizce (`TR` / `EN`) arayüz desteği.

---

## Yerel Derleme ve Otomatik CI (Local Build & GitHub Actions)

### Yerel Depo Derleme (`scripts/build-repo.sh`)

Paketler, git çalışma dizinini kirletmeden geçici (`mktemp -d`) klasörlerde derlenir:

```bash
# Tüm paketleri derle ve x86_64/ veritabanını güncelle
./scripts/build-repo.sh

# Yalnızca tek bir paketi derle
./scripts/build-repo.sh --pkg linuwu-sense-gui

# Kaynak önbelleğini temizleyerek sıfırdan derle
./scripts/build-repo.sh --clean

# Önbellekteki kaynaklarla çevrimdışı / güncellemesiz derle
./scripts/build-repo.sh --offline --pkg linuwu-sense-dkms
```

> **GitHub Raw Symlink Notu:** `raw.githubusercontent.com` sembolik linkleri ikili dosya yerine hedef metni olarak sunduğundan, `scripts/build-repo.sh` her derlemede `mesarchrepo.db` ve `mesarchrepo.files` sembolik linklerini gerçek `.tar.gz` kopyalarıyla değiştirir ve `x86_64/SHA256SUMS` dosyasını üretir.

### GitHub Actions Otomasyonu

[`.github/workflows/build-repo.yml`](.github/workflows/build-repo.yml) iş akışı:
- `packages/**`, `src/**` veya `scripts/**` değişikliklerinde otomatik çalışır.
- Her hafta Pazartesi `04:00 UTC` zamanlamasıyla upstream `0x7375646F/Linuwu-Sense` güncellemelerini alır.
- `archlinux:base-devel` konteyneri içinde root olmayan `builder` kullanıcısıyla tüm paketleri derler, bütünlüğü doğrular ve değişen `x86_64/` çıktısını depoya gönderir.

---

## Sorun Giderme (Troubleshooting)

### 1. DKMS modülü kurulu ve derlenmiş mi?

```bash
dkms status
```

`linuwu_sense/...: installed` çıktısını görmelisiniz. Eğer `added` durumunda kaldıysa çalışan çekirdeğe uygun `*-headers` paketi eksiktir.

### 2. Modül yüklü mü ve `acer_wmi` engellenmiş mi?

```bash
lsmod | grep -E 'linuwu_sense|acer_wmi'
```

`linuwu_sense` görünmeli, `acer_wmi` görünmemelidir. `acer_wmi` hâlâ yüklüyse `/etc/modprobe.d/` içindeki kara liste yapılandırmasının etkinleşmesi için yeniden başlatın (gerekirse `sudo mkinitcpio -P` veya `sudo dracut-rebuild` çalıştırın).

### 3. `linuwu_sense` grubuna üyelik kontrolü

```bash
groups "$USER"
```

Listede `linuwu_sense` yoksa:

```bash
sudo usermod -aG linuwu_sense "$USER"
```

Ardından oturumu kapatıp açın veya yeniden başlatın.

### 4. `ENEK5130` ACPI / EC Notu

Bazı yeni Acer Nitro / Predator modellerinde klavye RGB veya EC denetleyicisi `ENEK5130` ACPI cihazı üzerinden çalışır ve desteklenen özellikler modelden modele değişebilir. Desteklenen cihaz listesi ve donanım uyumluluğu için upstream [Linuwu-Sense](https://github.com/0x7375646F/Linuwu-Sense) deposundaki dokümantasyona göz atın.

---

## Teşekkür ve Lisans (Credits & License)

- **Upstream Sürücü:** [0x7375646F/Linuwu-Sense](https://github.com/0x7375646F/Linuwu-Sense) — Acer Predator/Nitro Linux çekirdek sürücüsü.
- **Lisans:** [GNU General Public License v3.0 (GPL-3.0-or-later)](LICENSE).
