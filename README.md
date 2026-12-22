# MelodyGrabber (VST3)

Plugin de análise de áudio -> MIDI, inspirado no noteGRABBER 2. O áudio passa pelo plugin sem alteração;
você grava um trecho, ele analisa e mostra as notas, BPM e tom, e você arrasta o `.mid` para o Piano Roll.

## Como compilar pelo GitHub (sem instalar nada)
1. Crie um repositório no GitHub e envie todos os arquivos desta pasta (inclusive `.github/`).
2. Abra a aba **Actions** -> workflow **Build VST3** (roda sozinho a cada push; ou clique em *Run workflow*).
3. Ao terminar (~10-15 min na primeira vez), baixe o artefato **MelodyGrabber-VST3-Windows**.
4. Copie `MelodyGrabber.vst3` para `C:\Program Files\Common Files\VST3\`.
5. No FL Studio: *Options > Manage plugins > Find plugins*. Carregue no mixer, na pista onde a música toca.

## Novidades da v4
- **Nota de confiança (0-100%) por nota** e o controle **PRECISÃO**: esconde as notas duvidosas (as mais fracas ficam translúcidas). Muda na hora, sem reprocessar.
- **Segunda passada** ao parar a gravação (olha o trecho inteiro): junta fragmentos, absorve vibrato, verifica harmônicos "fantasmas" por síntese e inclui candidatas do resíduo.
- **Afinação automática:** mede o desvio do áudio (sample desafinado, A=432...) e refaz a grade de semitons já corrigida.
- **Modos:** Auto / Melodia / Baixo / Acordes (faixa de notas e polifonia adequadas a cada caso).
- **Knobs corrigidos:** giro suave sem atraso, arrasto sem travar (a reanálise agora roda em segundo plano), ponteiro com luz fixa e LED na ponta do anel.

## Como funciona o motor (resumo)
Espectrograma de Q constante -> escolha por soma de harmônicos com cancelamento -> rastreio no tempo -> confiança -> 2a passada.
Teste interno (`tests/eval.cpp`, áudio sintético difícil: vibrato, bateria, ruído, acordes e timbres extremos como "fundamental fraca"):
F1 de ~47% (v1) para ~75% (Precisão 65%: recall ~87%, precisão ~66%). Nos timbres comuns (saw, quadrada, EP, senoide) a precisão fica em ~80-93%.
Isso é áudio sintético; em músicas reais o resultado pode variar.

## Uso
1. Coloque o plugin numa pista do mixer e dê play na música.
2. **GRAVAR** -> toque o trecho -> **PARAR E ANALISAR**.
3. Ajuste **Gain**, **Range (limiar)**, **Nota mínima** e **Polifonia**: as notas se atualizam na hora.
4. **Ouvir** toca as notas detectadas; **Arrastar MIDI** (ou *Salvar .mid*) gera o arquivo.
   Notação de oitavas igual ao FL Studio (C5 = MIDI 60).

## Como funciona
- Espectrograma de Q constante (1 bin por semitom, C1 a C8, hop ~11,6 ms).
- Escolha de notas por frame: picos locais, remoção de harmônicos 2-6, correção de erro de oitava, até N vozes.
- Rastreio no tempo: junta frames, preenche pequenos buracos, separa notas repetidas, início no ponto de meia amplitude.
- BPM por autocorrelação do fluxo espectral (60-200); tom por Krumhansl-Schmuckler.
- `tests/test_analyzer.cpp` e `tests/eval.cpp` testam o motor sem JUCE (`eval.cpp` mede precisão/recall em áudio sintético):
  `g++ -O2 -std=c++17 tests/eval.cpp -o e && ./e`

## Observação sobre BPM no MIDI
O MIDI usa o BPM detectado no áudio. Se o projeto do FL estiver em outro BPM, marque
**Usar BPM do host no MIDI** para as notas caírem alinhadas ao tempo do projeto.
