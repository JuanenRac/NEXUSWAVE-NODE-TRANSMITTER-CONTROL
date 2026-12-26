<!-- =============================================================================
NEXUSWAVE-NODE-TRANSMITTER-CONTROL
Copyright (C) JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>
GPL-3.0-or-later - see LICENSE
============================================================================= -->

<p align="center">
  <img src="images/NEXUSWAVE_BANNER.svg" alt="NEXUSWAVE-NODE-TRANSMITTER-CONTROL banner" width="100%">
</p>

# NEXUSWAVE-NODE-TRANSMITTER-CONTROL

<p align="center">
  <a href="README.md">English</a> |
  <a href="README_spa.md">Español</a> |
  <a href="README_deu.md">Deutsch</a> |
  <a href="README_fra.md">Français</a> |
  <a href="README_ita.md">Italiano</a> |
  <a href="README_jpn.md">日本語</a> |
  <a href="README_zho.md">简体中文</a> |
  <b>Português</b>
</p>

### Telemetria, alarmes e controlo autorizado de transmissores

<p align="center">
  <img src="https://img.shields.io/badge/License-GPL--3.0--or--later-0284c7.svg" alt="License">
  <img src="https://img.shields.io/badge/Version-0.0.6-1d4ed8.svg" alt="Version">
  <img src="https://img.shields.io/badge/Maturity-functional-94a3b8.svg" alt="Maturity">
</p>

---

**Ponto da situação:** versão 0.0.6. Por agora, há umas primeiras peças que funcionam, experimentadas apenas com testes automáticos num PC; as restantes funções descritas abaixo estão previstas. Nada foi experimentado em hardware real.

| | |
|---|---|
| Testes | 9 (`ctest`, `unittest`) |

## Resumo

O NEXUSWAVE é uma plataforma modular de nós, subsistemas e ferramentas para gerar, processar, distribuir, supervisionar e controlar a radiodifusão FM analógica. Trabalha com MPX em banda base; não gera nem amplifica RF.

Gere transmissores compatíveis: telemetria, alarmes, interbloqueios e ordens de controlo de utilizadores autorizados. Não gera RF. As proteções críticas continuam a ser físicas ou de um controlador independente. A plataforma e as interfaces com o transmissor não estão decididas. Hoje tem, experimentado apenas com testes no PC: a máquina de estados dos encravamentos, uma sequência de potência simulada com inibição, disparos e tempos lidos de um ficheiro de definições, e as respostas às ordens do servidor (ACK ou NACK e depois concluída ou falhada), ficando o arranque dependente de uma permissão local desligada por omissão. O firmware não comanda nenhum dispositivo nem comunica com nenhum emissor. Para a placa Waveshare ESP32-P4-ETH o seu firmware tem ainda a rede, as definições pela porta série e as atualizações assinadas (de um pacote ou do GitHub, ambas desligadas por predefinição); não foi executado na placa. No chip pode dar leituras SIMULADAS do emissor (potência, ROE, temperaturas, alimentação e consumo), desligadas em cada arranque e ligadas pela porta série, com limites que levantam alarmes por MQTT e um painel web; nada é medido e nenhuma ordem liga a RF. Aceita também uma ordem de potência, desligada de origem e nunca acima do máximo definido no nó; só o emissor simulado tem um valor definido e, com a simulação desligada, a ordem é recusada. O administrador com sessão pode ligar a simulação no painel web. O painel web do nó agrupa as definições por áreas (nó e rede, painel e atualizações e, quando o nó as tem, áudio na rede e potência do transmissor), com nomes em oito línguas e uma lista para tudo o que se liga ou desliga; experimentado num PC, não numa placa. O nó pode seguir o seu próprio horário de potência, em simulação e desligado de fábrica.

## Estado do projeto

🟢 Feito e verificado · 🟡 Funciona, com limites conhecidos · 🟠 Feito em parte ou por verificar · 🔴 Por fazer

| Área | Estado | O que significa aqui |
|---|---|---|
| Software | 🟠 | Escrito em parte: existem as primeiras peças; as restantes funções previstas não estão escritas. |
| Testes | 🟠 | Testes automáticos num PC com dados inventados; sem equipamento real. |
| Hardware | 🔴 | Nada correu em hardware real. |
| Documentação | 🟠 | Oito README e primeiras notas; crescerá com o código. |

## Âmbito previsto

- Máquina de estados com interbloqueios que recusa ordens inseguras
- Alarmes e telemetria para o servidor
- Nunca anula uma proteção física

## Arquitetura

<p align="center">
  <img src="images/architecture.svg" alt="NEXUSWAVE-NODE-TRANSMITTER-CONTROL - Arquitetura" width="100%">
</p>

Partes principais: State machine, Interlocks, Alarms.

## Estrutura do repositório

<p align="center">
  <img src="images/repository-structure.svg" alt="NEXUSWAVE-NODE-TRANSMITTER-CONTROL - Estrutura do repositório" width="100%">
</p>

## Primeiros passos

Clone o repositório e execute a verificação e os testes (Python 3.11 ou superior; as restantes ferramentas dependem da linguagem do repositório):

```bash
git clone https://github.com/JuanenRac/NEXUSWAVE-NODE-TRANSMITTER-CONTROL.git
cd NEXUSWAVE-NODE-TRANSMITTER-CONTROL
python tools/nexuswave_ci_validate.py
python tools/nexuswave_project_tool.py build-test .
```

## Regras básicas

- Nada aqui está validado em hardware real; os resultados vêm de documentos, testes ou simuladores.
- As proteções críticas são físicas ou de um controlador independente; nenhuma função ou comando as anula e cada nó mantém autonomia local.
- Na bancada, use carga fictícia ou nenhum andar de RF e cumpra a lei do seu país.

## Repositórios relacionados

**NEXUSWAVE** é composto por repositórios independentes. Cada um tem a sua versão, os seus testes e o seu README; esta é a família completa:

* **[NEXUSWAVE-DOCS](https://github.com/JuanenRac/NEXUSWAVE-DOCS)** - Documentação, marca e gerador de README do NEXUSWAVE
* **[NEXUSWAVE-CORE](https://github.com/JuanenRac/NEXUSWAVE-CORE)** - Contratos, modelos e esquemas partilhados do NEXUSWAVE
* **[NEXUSWAVE-API](https://github.com/JuanenRac/NEXUSWAVE-API)** - Contrato HTTP, WebSocket e MQTT com versão do NEXUSWAVE
* **[NEXUSWAVE-SDK](https://github.com/JuanenRac/NEXUSWAVE-SDK)** - Bibliotecas cliente da API do NEXUSWAVE
* **[NEXUSWAVE-TEST](https://github.com/JuanenRac/NEXUSWAVE-TEST)** - Simuladores, vetores de conformidade e bancadas do NEXUSWAVE
* **[NEXUSWAVE-AUDIO-DSP](https://github.com/JuanenRac/NEXUSWAVE-AUDIO-DSP)** - Algoritmos DSP reutilizáveis e motores MPX e RDS
* **[NEXUSWAVE-FIRMWARE](https://github.com/JuanenRac/NEXUSWAVE-FIRMWARE)** - Software embebido comum dos nós NEXUSWAVE
* **[NEXUSWAVE-NODE-IP-MPX](https://github.com/JuanenRac/NEXUSWAVE-NODE-IP-MPX)** - Áudio IP para MPX estéreo e RDS
* **[NEXUSWAVE-NODE-RDS](https://github.com/JuanenRac/NEXUSWAVE-NODE-RDS)** - Nó de geração RDS
* **[NEXUSWAVE-NODE-AUDIO-PROCESSOR](https://github.com/JuanenRac/NEXUSWAVE-NODE-AUDIO-PROCESSOR)** - Nó de processamento de áudio e redundância de fontes
* **[NEXUSWAVE-NODE-MONITOR](https://github.com/JuanenRac/NEXUSWAVE-NODE-MONITOR)** - Monitor e analisador de áudio, MPX e RDS
* **NEXUSWAVE-NODE-TRANSMITTER-CONTROL** (este repositório) - Telemetria, alarmes e controlo autorizado de transmissores
* **[NEXUSWAVE-SERVER](https://github.com/JuanenRac/NEXUSWAVE-SERVER)** - Servidor de API do NEXUSWAVE
* **[NEXUSWAVE-NETWORK](https://github.com/JuanenRac/NEXUSWAVE-NETWORK)** - Transporte, descoberta e comunicação segura
* **[NEXUSWAVE-MONITORING](https://github.com/JuanenRac/NEXUSWAVE-MONITORING)** - Serviço de telemetria e alarmes do servidor
* **[NEXUSWAVE-UI](https://github.com/JuanenRac/NEXUSWAVE-UI)** - Componentes web partilhados e regras de design
* **[NEXUSWAVE-STUDIO](https://github.com/JuanenRac/NEXUSWAVE-STUDIO)** - Consola web do NEXUSWAVE
* **[NEXUSWAVE-HMI-LOCAL](https://github.com/JuanenRac/NEXUSWAVE-HMI-LOCAL)** - Ecrã tátil local de operação
* **[NEXUSWAVE-HMI-NETWORK](https://github.com/JuanenRac/NEXUSWAVE-HMI-NETWORK)** - Um painel autónomo para a bancada ou a parede: um ecrã tátil ESP32-P4 de 10,1 polegadas que funciona sozinho e chega ao servidor por Ethernet ou Wi-Fi
* **[NEXUSWAVE-HARDWARE](https://github.com/JuanenRac/NEXUSWAVE-HARDWARE)** - Eletrónica, mecânica e cadeia MPX analógica
* **[NEXUSWAVE-TOOLS](https://github.com/JuanenRac/NEXUSWAVE-TOOLS)** - Utilitários de teste, diagnóstico e manutenção
* **[NEXUSWAVE-UPDATER](https://github.com/JuanenRac/NEXUSWAVE-UPDATER)** - Instala e atualiza o NEXUSWAVE num computador
* **[NEXUSWAVE-ANDROID](https://github.com/JuanenRac/NEXUSWAVE-ANDROID)** - Operação remota e supervisão em Android
* **[NEXUSWAVE-IOS](https://github.com/JuanenRac/NEXUSWAVE-IOS)** - Operação e supervisão remotas no iPhone
* **[NEXUSWAVE-WATCH-ANDROID](https://github.com/JuanenRac/NEXUSWAVE-WATCH-ANDROID)** - Estado e alarmes num relógio Wear OS

## 👤 Autor

**JuanenRac (Electro Hobby 3D)** · electrohobby3d@gmail.com

## Licença

GPL-3.0-or-later. Ver [LICENSE](LICENSE). Verifique as licenças do código de terceiros antes de o reutilizar.
