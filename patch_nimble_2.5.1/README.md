# Patch da NimBLE-Arduino 2.5.1 para a ponte do S16

Estes arquivos substituem os originais da biblioteca **NimBLE-Arduino 2.5.1**.
Só servem para a 2.5.1: se a biblioteca for atualizada, as mudanças precisam ser refeitas na versão nova.

Pasta da biblioteca: `Documents\Arduino\libraries\NimBLE-Arduino\src\`

| Arquivo | Destino (dentro de `src\`) | Por quê |
|---|---|---|
| `nimconfig.h` | `nimconfig.h` | Anúncio estendido com 2 instâncias (a v5 MIDIA anuncia 2 identidades) e **8 conexões** (era 6 até 10/12/2026; na ponte C3: roda + controle + radar + 4 apps): o rádio do ESP32 é configurado a partir desse número, e com o padrão (3) os anúncios são recusados. **+ `CONFIG_BT_NIMBLE_HOST_BASED_PRIVACY 1`** **+ `CONFIG_BT_NIMBLE_MAX_BONDS 8`** (controles BLE de dedo na ponte C3; com 3, parear o 4º apagava o mais antigo) (PAREAMENTO_V2: resolve o endereço do celular no host, sem ligar a resolução no controlador) |
| `ble_svc_gap.c` | `nimble\nimble\host\services\gap\src\` | Generic Access igual ao da roda (2A00/2A01 com escrita, 2A04, 2AC9) — o EUC World confere |
| `ble_svc_gatt.c` | `nimble\nimble\host\services\gatt\src\` | Generic Attribute igual ao da roda (só 2A05, com Read) |
| `ble_gap.c` | `nimble\nimble\host\src\` | Corrige bug: arrays indexados pelo número da conexão estouravam com handle ≥ 4 (reinícios ao desconectar) |
| `ble_hs_hci_evt.c` | `nimble\nimble\host\src\` | Mesma correção (declaração externa de um dos arrays) |

Todas as mudanças estão marcadas com `PATCH S16` no código.

## Ao trocar de PC ou atualizar a biblioteca

1. Instale a NimBLE-Arduino **2.5.1** (Gerenciador de Bibliotecas → escolher a versão).
2. Copie estes 5 arquivos para os destinos acima.
3. Sintoma de patch faltando: EUC World recusa a ponte (GAP/GATT), reinícios ao desconectar apps (ble_gap / ble_hs_hci_evt) ou erro de compilação em `NimBLEExtAdvertising` (nimconfig.h).
