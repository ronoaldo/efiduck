<p align="center">
  <img src="docs/logo.svg" alt="logo do efiduck" width="220">
</p>

<h1 align="center">efiduck</h1>

<p align="center">
  <em><a href="README.md">English</a> | Português (PT-BR)</em>
</p>

<p align="center">
  Driver e chainloader UEFI minúsculos, sem dependências externas, para customizar o identificador SMBIOS Type 1 do seu PC montado em casa diretamente na RAM, sem nunca tocar na Flash da BIOS.
</p>

---

## Por que eu criei o `efiduck`

Quem monta o próprio PC com placa-mãe de varejo (no meu caso, uma ASUS TUF Gaming X570-PLUS/BR) já deve ter reparado que o Windows, o `fwupdmgr` e o `/sys/class/dmi/id/product_name` acabam exibindo o computador como:

```text
Manufacturer:  System manufacturer
Product Name:  System Product Name
Version:       System Version
Serial Number: System Serial Number
Family:        To be filled by O.E.M.
```

A placa-mãe em si já vem identificada corretamente na tabela SMBIOS Type 2 (*Base Board*), mas a Type 1 (*System Information*) fica com esses *placeholders* genéricos reservados para montadoras OEM.

Gravar esses campos de forma permanente na Flash SPI da placa-mãe exige utilitários proprietários (distribuídos apenas sob NDA para fabricantes), costuma esbarrar em travas de escrita do firmware e ainda pode voltar ao padrão na próxima atualização de BIOS. Eu queria uma solução limpa, aberta e sem risco de mexer na Flash.

O **`efiduck`** é um projeto pequeno em C *freestanding* (binários PE32+ de ~11–12 KB, sem dependências externas) que lê um arquivo texto `efiduck.conf` da sua partição EFI e atualiza os campos da SMBIOS Type 1 **apenas na RAM** durante o boot, usando a API padrão `EFI_SMBIOS_PROTOCOL.UpdateString()` da especificação UEFI.

*Se dá boot como uma workstation customizada e reporta `Product Name` de workstation customizada...*

---

## Como funciona (e por que é seguro)

O mesmo código-base gera dois binários UEFI e um testador interativo:

- **`efiduck.efi`** (*UEFI Boot Service Driver*, subsystem 11): pensado para ser carregado automaticamente pelo **rEFInd** (`drivers_x64/`) ou por placas que respeitam `DriverOrder`.
- **`efiduck-chain.efi`** (*UEFI Application Chainloader*, subsystem 10): um mini *pre-loader* para placas que ignoram `DriverOrder` (como a minha ASUS X570), permitindo continuar usando GRUB, systemd-boot ou Windows Boot Manager direto pelo `BootOrder`.
- **`efiduck-test.efi` / `efiduck-test.iso`**: um testador UEFI interativo para colocar em um pendrive com Ventoy (ou subir numa VM) e validar se a sua placa-mãe aceita `EFI_SMBIOS_PROTOCOL.UpdateString()` antes de mexer na sua partição EFI principal.

Algumas decisões de segurança fazem parte do design desde o início:

- Tudo roda somente na RAM. Desligou o PC ou removeu o `.efi`, o hardware volta exatamente ao padrão de fábrica.
- Se o `efiduck.conf` não existir, estiver mal formatado ou o protocolo SMBIOS não estiver disponível, o `efiduck.efi` apenas imprime um aviso e retorna `EFI_SUCCESS` (*fail-safe*), sem travar o boot.
- O campo `uuid` é ignorado de propósito. Alterar o UUID (ou o número de série) pode afetar a ativação digital do Windows e a identidade do dispositivo, então o `efiduck` nunca mexe no UUID.
- Zero dependências externas: sem baixar gigabytes do EDK II, sem `gnu-efi` e sem alocação dinâmica (`malloc`). Os offsets dos protocolos UEFI 2.10 e PI 1.7 são validados em tempo de compilação com `_Static_assert(offsetof(...))`.

---

## Configuração (`efiduck.conf`)

Coloque o `efiduck.conf` na mesma pasta do `efiduck.efi` ou do `efiduck-chain.efi` na partição EFI (se não encontrar lá, ele tenta o fallback `\EFI\efiduck\efiduck.conf`). Você pode começar pelo arquivo de exemplo em [testdata/efiduck.conf](testdata/efiduck.conf):

```ini
# Deixe qualquer campo comentado ou vazio para manter o valor original da placa-mãe.
manufacturer = ASUSTeK COMPUTER INC.
product_name = "Jupiter Workstation - TUF X570-PLUS/BR"
version      = 1.0
sku_number   = JUPITER-X570
family       = Custom Desktop

# Usado pelo efiduck-chain.efi para chamar o bootloader real em seguida
chainload    = \EFI\Debian\shimx64.efi

# ATENCAO: alterar serial_number pode afetar a ativacao do Windows ou a Conta Microsoft.
# serial_number = JUPITER-0001

# Depois de testar, deixe false (evita tambem que o rEFInd pause na saida de texto do driver)
verbose = false
```

Dica prática: o `systemd` (`hostnamectl`) converte parênteses `(` `)` em `_`. Evitar parênteses no `product_name` deixa o texto igualzinho no `dmidecode`, no `hostnamectl` e no Windows.

| Chave | Alias | Campo SMBIOS Type 1 | Limite |
| :--- | :--- | :--- | :--- |
| `manufacturer` | | Manufacturer | 64 chars ASCII |
| `product_name` | `product` | Product Name | 64 chars ASCII |
| `version` | | Version | 64 chars ASCII |
| `serial_number` | `serial` | Serial Number (use com cuidado) | 64 chars ASCII |
| `sku_number` | `sku` | SKU Number | 64 chars ASCII |
| `family` | | Family | 64 chars ASCII |
| `chainload` | | Caminho do próximo bootloader para o `efiduck-chain.efi` | 128 chars ASCII |
| `verbose` | | Logs no console UEFI (`true` / `false`) | booleano |

### Como descobrir o seu caminho de `chainload`

Cada distro ou sistema instala seu bootloader em uma pasta diferente da ESP, então o `efiduck-chain.efi` pede esse caminho explicitamente no `efiduck.conf`. No Linux, dá para descobrir o seu em um único comando:

```bash
efibootmgr -v
```

Olhe o número do **`BootCurrent`** e copie exatamente o que aparece dentro de `File(...)`. Alguns caminhos comuns:

| Sistema / Bootloader | Caminho típico (`chainload`) |
| :--- | :--- |
| Debian (Secure Boot) | `\EFI\Debian\shimx64.efi` |
| Ubuntu / Linux Mint (Secure Boot) | `\EFI\ubuntu\shimx64.efi` |
| Fedora (Secure Boot) | `\EFI\fedora\shimx64.efi` |
| systemd-boot (Arch, Pop!_OS, etc.) | `\EFI\systemd\systemd-bootx64.efi` |
| Windows | `\EFI\Microsoft\Boot\bootmgfw.efi` |

---

## Compilação e testes

No Debian ou Ubuntu, instale o compilador cruzado e as ferramentas de teste (QEMU/OVMF):

```bash
sudo apt install gcc-mingw-w64-x86-64 gcc make qemu-system-x86 ovmf sbsigntool mtools xorriso
```

Depois, compile e rode os testes:

```bash
make                   # Gera build/efiduck.efi e build/efiduck-chain.efi
make tester            # Gera tambem build/efiduck-test.efi
make iso               # Gera build/efiduck-test.iso (pronto para Ventoy / VM)
make test              # Testes unitarios nativos em C com ASan + UBSan
make e2e               # Teste E2E no QEMU + OVMF para efiduck.efi
make e2e-secboot       # Teste E2E no QEMU + OVMF para efiduck.efi com Secure Boot imposto
make e2e-chain         # Teste E2E no QEMU + OVMF para efiduck-chain.efi
make e2e-chain-secboot # Teste E2E no QEMU + OVMF para efiduck-chain.efi com Secure Boot imposto
make check             # Roda os testes unitarios + todas as 4 suites E2E no QEMU/OVMF
```

---

## Secure Boot: UEFI `db` vs. MOK (dual-boot Linux + Windows)

Um detalhe que só fica bem claro na prática em dual-boot é a diferença entre enrolar a chave na **`db` da UEFI** e no **MOK**:

| Onde a chave fica | Quem confia nela | Onde funciona |
| :--- | :--- | :--- |
| **UEFI `db`** (BIOS Key Management -> Append) | O firmware da placa-mãe diretamente | `efiduck-chain.efi`, `DriverOrder`, rEFInd direto, UEFI Shell, ISO no Ventoy, Windows e Linux |
| **MOK** (`mokutil --import`) | Apenas o `shimx64.efi` (e o que roda *depois* dele) | rEFInd carregado atrás do `shimx64.efi` (**não** autoriza `efiduck-chain.efi` nem `DriverOrder`) |

### Assinando com sua própria chave local (UEFI `db`)

Manter a chave privada só na sua máquina é o modelo mais seguro, porque você não precisa confiar na chave de terceiros dentro da `db` da placa-mãe:

1. Gere uma chave X.509 dedicada (mantenha o `.key` restrito ao `root` e fora do Git):
   ```bash
   sudo mkdir -p /etc/efiduck/keys && sudo chmod 700 /etc/efiduck/keys
   sudo openssl req -newkey rsa:2048 -nodes \
     -keyout /etc/efiduck/keys/efiduck-db.key \
     -new -x509 -sha256 -days 3650 \
     -subj "/CN=efiduck UEFI Secure Boot Key/" \
     -out /etc/efiduck/keys/efiduck-db.crt
   sudo chmod 600 /etc/efiduck/keys/efiduck-db.key
   sudo openssl x509 -in /etc/efiduck/keys/efiduck-db.crt -outform DER \
     -out /etc/efiduck/keys/efiduck-db.cer
   ```
   *(A maioria das placas, incluindo a BIOS da ASUS, aceita `.cer` em formato DER direto. Se a sua BIOS pedir uma EFI Signature List `.esl`, basta converter com `cert-to-efi-sig-list` do pacote `efitools`.)*

2. Assine os binários e confira as assinaturas:
   ```bash
   sudo sbsign --key /etc/efiduck/keys/efiduck-db.key \
     --cert /etc/efiduck/keys/efiduck-db.crt \
     --output build/efiduck-signed.efi build/efiduck.efi
   sudo sbsign --key /etc/efiduck/keys/efiduck-db.key \
     --cert /etc/efiduck/keys/efiduck-db.crt \
     --output build/efiduck-chain-signed.efi build/efiduck-chain.efi

   sudo sbverify --cert /etc/efiduck/keys/efiduck-db.crt build/efiduck-signed.efi
   sudo sbverify --cert /etc/efiduck/keys/efiduck-db.crt build/efiduck-chain-signed.efi
   ```

3. Copie `efiduck-db.cer` para um pendrive FAT32, entre na BIOS em **Secure Boot** -> **Key Management** -> **Authorized Signatures (`db`)** e escolha **Append** (nunca Delete ou Replace, para manter intactas todas as chaves da Microsoft usadas pelo Windows e pelo `shim` do Linux).

### Alternativa com MOK (rEFInd atrás do `shimx64.efi`)

Se você rodar o rEFInd carregado pelo `shimx64.efi`, dá para importar o certificado via `mokutil` sem tocar na `db` da BIOS:

```bash
sudo mokutil --import /etc/efiduck/keys/efiduck-db.cer
```

Um detalhe importante no Debian/Ubuntu com Secure Boot ativo: faça *chainload* sempre em `\EFI\Debian\shimx64.efi` e não direto em `grubx64.efi`. Sem o `shim` registrar o protocolo `EFI_SHIM_LOCK_PROTOCOL`, o GRUB recusa carregar o kernel com `shim_lock protocol not found`.

---

## Como testar e instalar no hardware real

### 1. Primeiro teste seguro via `efiduck-test.iso` (Ventoy ou VM)

Antes de alterar qualquer coisa na sua partição EFI, gere a ISO de teste e copie para um pendrive com Ventoy:

```bash
make iso
# Ou usando seus binarios ja assinados para Secure Boot:
make iso \
  ISO_DRIVER=build/efiduck-signed.efi \
  ISO_TESTER=build/efiduck-test-signed.efi \
  ISO_CONF=/caminho/para/efiduck.conf
```

Ao dar boot no `efiduck-test.iso`, ele mostra o SMBIOS Type 1 `[BEFORE]`, carrega o `efiduck.efi`, exibe o `[AFTER]` lido tanto pelo `EFI_SMBIOS_PROTOCOL` quanto pela `ConfigurationTable` bruta, e abre um menu de 1 tecla para subir Debian (`shimx64.efi`), Windows (`bootmgfw.efi`) ou voltar ao Ventoy.

### 2. Carregamento automático com `efiduck-chain.efi` (mantém GRUB / systemd-boot / Windows)

Funciona em qualquer placa-mãe UEFI, mesmo nas que ignoram `DriverOrder`:

```bash
sudo mkdir -p /boot/efi/EFI/efiduck
sudo cp build/efiduck-chain-signed.efi /boot/efi/EFI/efiduck/efiduck-chain.efi
sudo cp /caminho/para/seu/efiduck.conf /boot/efi/EFI/efiduck/efiduck.conf

# Ajuste --disk e --part para a sua particao EFI
sudo efibootmgr --create --disk /dev/nvme1n1 --part 1 \
  --label "efiduck (chain)" --loader '\EFI\efiduck\efiduck-chain.efi'
```

Dica: teste a entrada nova uma primeira vez com `sudo efibootmgr --bootnext <NUM>` antes de colocá-la em primeiro no `BootOrder`, e deixe sempre o seu bootloader original logo atrás na ordem como fallback.

### 3. Carregamento automático via rEFInd (`drivers_x64/`)

Se você já usa o rEFInd (ou curte personalizar o boot visualmente com temas):

```bash
sudo mkdir -p /boot/efi/EFI/refind/drivers_x64
# Com Secure Boot ativo, assine o refind_x64.efi com a mesma chave efiduck-db.key:
sudo sbsign --key /etc/efiduck/keys/efiduck-db.key \
  --cert /etc/efiduck/keys/efiduck-db.crt \
  --output /boot/efi/EFI/refind/refind_x64.efi \
  /usr/share/refind/refind/refind_x64.efi

sudo cp build/efiduck-signed.efi /boot/efi/EFI/refind/drivers_x64/efiduck.efi
sudo cp /caminho/para/seu/efiduck.conf /boot/efi/EFI/refind/drivers_x64/efiduck.conf
```

Depois de validar, mude para `verbose = false` no `efiduck.conf` (o rEFInd pausa por alguns segundos sempre que um driver imprime texto no console).

### 4. UEFI `DriverOrder` (em placas que respeitam essa variável)

```bash
sudo efibootmgr --driver --create --disk /dev/nvme1n1 --part 1 \
  --label "efiduck" --loader '\EFI\efiduck\efiduck.efi'
```

Na prática, várias placas consumer (incluindo a minha ASUS TUF Gaming X570-PLUS/BR na BIOS 5031) ignoram `DriverOrder` durante o boot. Se for o caso da sua, use o `efiduck-chain.efi` ou o rEFInd.

### Nota sobre TPM e criptografia de disco

- **Linux LUKS + TPM2 (`clevis` / `systemd-cryptenroll`):** as tabelas SMBIOS entram na medição do **PCR 1**. Se o seu desbloqueio automático via TPM estiver vinculado apenas ao **PCR 7** (Secure Boot), alterar o SMBIOS não quebra o boot sem senha. Porém, adicionar uma nova chave na `db` da UEFI altera o PCR 7 uma única vez; no próximo boot do Linux, digite sua senha manual do LUKS e re-sele o slot (por exemplo: `sudo clevis luks regen -d /dev/nvme1n1p2 -s 2`).
- **Windows BitLocker:** se o BitLocker estiver ativo, suspenda antes e guarde sua chave de recuperação de 48 dígitos antes de enrolar chaves no Secure Boot ou testar alterações de SMBIOS.

---

## Hardware testado

| Placa-mãe | Firmware / BIOS | Secure Boot | Cenários validados |
| :--- | :--- | :--- | :--- |
| ASUS TUF GAMING X570-PLUS/BR | AMI Aptio V (BIOS 5031) | Ativo (chave própria adicionada via Append na `db`) | Debian 13 + Windows 11 Pro via `efiduck-chain.efi`, rEFInd `drivers_x64/` e `efiduck-test.iso` (a placa ignora `DriverOrder`) |
| QEMU q35 + OVMF | EDK II OVMF 4M | Desativado e Imposto (`sbsign`) | Suítes E2E automatizadas no CI para driver e chainloader |

---

## Estrutura do projeto

```text
include/          Headers minimos UEFI 2.10 / PI 1.7 e APIs de SMBIOS, config, path e core
src/              Implementacao em C freestanding (driver.c, chainloader.c, efi_core.c, smbios.c, config.c)
tools/            Testador interativo para hardware real (efiduck_test.c)
tests/            Testes unitarios nativos em C (ASan/UBSan) e harnesses E2E em QEMU/OVMF
testdata/         efiduck.conf de exemplo usado nos testes unitarios, E2E e ISO
docs/             Logos minimalistas em SVG transparente e PNG 1024x1024
```

---

## Licença

Distribuído sob a [Licença MIT](LICENSE). Happy Hacking!
