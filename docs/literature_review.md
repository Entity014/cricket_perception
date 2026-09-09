# Literature Review: Acoustic Prediction of Cricket Growth Stage

Scope: supervised, acoustic-only classification of cricket growth stage (nymph → sub-adult → young adult → mature adult), for the [main.cpp](../hardware/firmware/src/main.cpp) / `classifier.py` pipeline. Compiled 2026-09-09.

## 1. บทนำและขอบเขต

โปรเจกต์นี้ต้องการทำนาย **growth stage** ของจิ้งหรีด (ไม่ใช่ species, ไม่ใช่ behavior/song-type) จากเสียงเพียงอย่างเดียว โดยมี taxonomy ~4 ระยะ (nymph, sub-adult, และอีก 2 ระยะที่ยังไม่ confirm ชื่อ) และใช้โครงสร้างฟาร์ม 1 บ่อ = 1 stage เป็น ground-truth label แหล่งข้อมูล

งานวิจัยด้าน insect bioacoustics ที่มีอยู่แบ่งได้เป็น 4 กลุ่มหลักที่เกี่ยวข้องกับหัวข้อนี้: (1) กลไกทางชีวกลศาสตร์ของการเกิดเสียงและพัฒนาการของมัน (2) การจำแนกชนิดสัตว์ด้วยเสียง (species classification) ซึ่งเป็นสายงานที่พัฒนาไปไกลที่สุด (3) การประมาณอายุ/ระยะเจริญเติบโตด้วยเสียง ซึ่งยังมีงานน้อยมากโดยเฉพาะในแมลง และ (4) การประยุกต์ใช้เสียงในฟาร์มจิ้งหรีดเชิงพาณิชย์

**ข้อสรุปสำคัญล่วงหน้า:** ไม่พบงานวิจัยที่ทำ acoustic-based growth-stage classification ในจิ้งหรีดโดยตรง — นี่คือ research gap ที่สนับสนุนความ novel ของวิทยานิพนธ์ แต่ก็หมายความว่าไม่มี baseline/benchmark ให้เทียบโดยตรง ต้องประกอบความรู้จากงานที่ใกล้เคียงที่สุด (species classification methodology + call-maturation biology + insect stridulation ontogeny)

## 2. กลไกการเกิดเสียงและพัฒนาการของมัน (สำคัญที่สุดต่อ scope ของ thesis)

นี่คือกลุ่มงานที่ตอบคำถาม **"ระยะไหนของจิ้งหรีดที่มีเสียงให้จำแนกได้บ้าง"** ซึ่งเป็นความเสี่ยงหลักของโปรเจกต์ (ตามที่บันทึกไว้ว่า "ถ้า early stage ไม่มีเสียงแยกได้ ถือเป็น scope limitation ที่ยอมรับได้")

- **Thakare (1969)**, *On the Morphogenesis of the Sound Producing Organs... in Gryllus bimaculatus* — โครงสร้างเสริม (auxiliary structures) ของอวัยวะสร้างเสียงเริ่มก่อตัวตั้งแต่ nymphal instar หลังๆ แต่โครงสร้างที่จำเป็นจริงๆ คือ **"the file"** (แถวฟันบนปีก) **ปรากฏเฉพาะหลัง imaginal moult (การลอกคราบครั้งสุดท้ายสู่ตัวเต็มวัย) เท่านั้น**
- **ผลที่ตามมาโดยตรง:** nymph (และอาจรวมถึง sub-adult ระยะต้น) **ไม่มีโครงสร้างที่ใช้ stridulate ได้เลย** → ยืนยัน hypothesis ที่มีอยู่แล้วในโปรเจกต์ว่า early stage อาจ "ไม่มีเสียงให้จำแนก" นี่ไม่ใช่ความเสี่ยงที่ไม่รู้ที่มา แต่มีหลักฐานทางสัณฐานวิทยารองรับ ควรอ้างอิงตรงนี้ตอนเขียน scope-limitation ของ thesis
- **Neiro (2021)**, *Postembryonic development of the two-spotted field cricket (Gryllus bimaculatus): a staging system*, bioRxiv — เสนอ staging system มาตรฐานสำหรับนับ instar ของ *G. bimaculatus* ทั้งวงจรชีวิต มีประโยชน์ถ้าทีมต้องอ้างอิง instar-based taxonomy ที่ตีพิมพ์แล้ว มาเทียบ/ตั้งชื่อ 4 stage ของฟาร์ม (โดยเฉพาะ stage 3-4 ที่ยังไม่ confirm ชื่อ)
- **Miyashita (2017/2020)**, *Calling song maturity in two-spotted cricket, Gryllus bimaculatus* — แม้จะอยู่ใน "adult" ทั้งหมด แต่ peak frequency ของ calling song **ไม่คงที่ทันทีหลัง molt**: เริ่มที่ ~4.9 kHz วันที่ 3 หลัง molt แล้วค่อยๆ ขยับ/เสถียรตัวที่ ~5.8 kHz เมื่ออายุ ~2 สัปดาห์ พร้อม variance ที่ลดลงเรื่อยๆ กลไกที่เสนอ (helium-substitution experiment) คือความหนาแน่นของอากาศ/การแข็งตัว (sclerotization) ของปีกยังไม่สมบูรณ์ในตัวเต็มวัยอายุน้อย — **นี่คือหลักฐานเชิงปริมาณชิ้นแรกที่บ่งชี้ว่าเสียงมี "อายุสัญญาณ" (acoustic ontogeny) ต่อเนื่องแม้ในช่วง adult** ซึ่งอาจแปลว่า "young adult" vs "mature adult" (2 ระยะที่ยังไม่ confirm ชื่อของฟาร์ม) แยกกันได้ด้วยเสียงจริง ไม่ใช่แค่ nymph vs adult
- ระยะเวลาระหว่าง eclosion (ลอกคราบครั้งสุดท้าย) ถึงเริ่ม sing ครั้งแรก: หลักฐานทั่วไปจาก tree cricket และแหล่งข้อมูลทั่วไปชี้ว่าใช้เวลา **ราว 2-4 วัน** ให้ cuticle แข็งตัวและ sexual maturity ก่อนเริ่ม calling song — ควรตรวจสอบเพิ่มเติมเฉพาะสปีชีส์ของฟาร์ม เพราะเป็นตัวกำหนด "silent window" ที่ acoustic classifier จะ mislabel เป็น non-signal

## 3. การจำแนกชนิดด้วยเสียง (Acoustic Species Classification) — sibling methodology

สายงานนี้พัฒนาไปไกลและให้ methodology ที่ยืมมาใช้ได้โดยตรง แม้ target จะเป็น species ไม่ใช่ stage:

- **MFCC/LFCC เป็น feature มาตรฐาน**: "Acoustic Classification of Singing Insects Based on MFCC/LFCC Fusion" (Applied Sciences, 2019, doi:10.3390/app9194097) รายงาน accuracy ถึง 98.07% บน 343 สปีชีส์แมลงโดยใช้ MFCC+LFCC fusion — ตอกย้ำว่า MFCC เป็น default feature ที่ควรใช้เป็น baseline
- **Chesmore-style time-domain signal coding + ANN** สำหรับ British Orthoptera (grasshoppers) — ใช้ได้ในสภาพ field ที่มี noise สูง เป็นทางเลือกที่ไม่ต้องพึ่ง spectrogram/CNN หนักๆ
- **PULSE — "Decoding Insect Song: A Multitask Semisupervised Orthoptera Bioacoustic Classifier"** (arXiv:2606.13236, 2026) — framework ล่าสุดที่รวม weakly-supervised species classification + self-supervised learning บน field audio ที่ไม่มี label + knowledge distillation จาก general-purpose bioacoustic model น่าสนใจเพราะ**แก้ปัญหา label-scarcity แบบเดียวกับที่ thesis นี้จะเจอ** (ยังไม่มี labeled growth-stage dataset) ควรอ่านละเอียดเป็นแรงบันดาลใจเชิง architecture
- **Dataset ขนาดใหญ่ที่มีอยู่แล้ว**: InsectSet459 (Faiß, Ghani & Stowell, 2025, arXiv:2503.15074 / Scientific Data 2026) — 459 สปีชีส์ Orthoptera+Cicadidae, 26,399 ไฟล์เสียง, 226.6 ชั่วโมง; InsectSound1000 (2024) — dataset สำหรับ deep learning insect sound recognition **แต่ทั้งสอง dataset ไม่มี life-stage/age metadata** (ยืนยันจากการอ่าน abstract) — สนับสนุนว่าไม่มี public dataset ที่ใช้ pretrain ตรงกับ task นี้ได้เลย ต้องเก็บเองทั้งหมด
- Adaptive frontend (LEAF) ให้ผลดีกว่า mel-spectrogram แบบตายตัวในงาน insect recognition — ทางเลือกสำหรับ feature extraction ถ้า MFCC baseline ไม่พอ

## 4. การประมาณอายุ/ระยะเจริญเติบโตด้วยเสียง — จุดที่วรรณกรรมบางที่สุด

นี่คือ**หัวใจของ research gap**:

- ไม่พบงานที่ทำ acoustic growth-stage/age classification ในจิ้งหรีดหรือ Orthoptera โดยตรง
- งานใกล้เคียงที่สุดข้ามสปีชีส์คือ **"Sex and age determination in European lobsters using AI-Enhanced bioacoustics"** (arXiv:2511.16848, 2025) — เป็น analog ที่ดี (arthropod ที่ไม่ใช่แมลง, ใช้เสียง/เสียงจากพฤติกรรมมาทำนาย sex+age ด้วย AI) ควรอ่านเพื่อดู pipeline/feature choice แม้ biology จะต่างกันมาก
- พบอ้างอิงถึงงานที่ตั้ง "age classification เป็น binary problem (Adult vs Juvenile)" ด้วย MFCC (40/50/60-dim) และโมเดล RF/XGBoost/MLP/NB/SVM/KNN + 1D-CNN/1D-DCNN ได้ accuracy ≥97% — **แหล่งที่มาของผลลัพธ์นี้ไม่ยืนยันชัดว่าเป็นแมลงหรือสปีชีส์ใด** (การค้นหาไม่สามารถ trace กลับไปยัง paper ต้นทางที่ชัดเจนได้) ต้องตรวจสอบเพิ่มก่อนอ้างอิงในตัว thesis — บันทึกไว้เป็น "lead ที่ต้องสืบต่อ" ไม่ใช่ fact ที่ยืนยันแล้ว
- Larval-sound literature (stored-product insects) พบว่า spectral/temporal features **ไม่ต่างกันมากระหว่างอายุของ larva ในเนื้อไม้ชนิดเดียวกัน** — เป็นสัญญาณเตือนว่า acoustic age-discrimination อาจ "signal อ่อน" ในบาง developmental window ไม่ใช่เรื่องที่รับประกันว่าจะแยกได้ง่ายเสมอไป

**สรุปสำหรับ thesis:** ต้องพิสูจน์เองว่า MFCC/spectral features แยก stage ได้จริงหรือไม่ — ไม่มี prior study ยืนยันโดยตรงทั้งในทางบวกหรือลบสำหรับจิ้งหรีด งานของ Miyashita (§2) เป็นหลักฐานเชิงบวกที่ใกล้ที่สุดเท่าที่มี (peak frequency drift ตามอายุใน adult)

## 5. การประยุกต์ใช้เสียงในฟาร์มจิ้งหรีดเชิงพาณิชย์

- **Kyalo et al. (2024)**, *A convolutional neural network with image and numerical data to improve farming of edible crickets as a source of food—A decision support system*, Frontiers in Artificial Intelligence 7:1403593 — งานที่ใกล้เคียงกับ deployment context ของ thesis นี้ที่สุด:
  - ใช้ *Gryllus bimaculatus* จากฟาร์ม เก็บเสียง + วิดีโอ พร้อม temperature/humidity
  - Feature: MFCC, LFCC, chroma; ทั้ง shallow ML (SVM/kNN/RF) และ deep learning บน spectrogram (ResNet152V2 ได้ accuracy 99.42%, F1 98.54%)
  - Target คือ **behavior class** (calling / aggression / courtship) ไม่ใช่ growth stage — ยืนยันอีกครั้งว่า growth-stage ยังเป็นช่องว่าง
  - Deployment จริง: IoT sensor เก็บ audio 3 วินาที ทุก 5 นาที ส่งขึ้น dashboard พร้อม alert — เป็น reference architecture ที่ตรงกับ firmware ปัจจุบันของโปรเจกต์ (per-node recording + label ผ่าน `Preferences`/NVS ใน [main.cpp](../hardware/firmware/src/main.cpp)) ควรอ้างอิงตอนออกแบบ sampling schedule/duty cycle
  - พบว่า humidity/temperature เป็น top predictive feature คู่กับ acoustic tone — เป็นข้อมูลสนับสนุน (ไม่ใช่ขัดแย้ง) กับมติของโปรเจกต์นี้ที่ตัดสินใจเก็บ temp/humidity ไว้เป็น context เท่านั้น ไม่ใช้เป็น classifier input โดยตรง — ควรระบุใน thesis ว่าเป็น deliberate scope decision ที่ต่างจากงานนี้ ไม่ใช่ oversight

## 6. Dolbear's Law และความสัมพันธ์อุณหภูมิ–เสียง (เกี่ยวข้องกับ `behavior.py` ที่มีอยู่)

- Dolbear (1897) เสนอความสัมพันธ์เชิงเส้นระหว่าง chirp rate กับอุณหภูมิ แม่นยำที่สุดใน snowy tree cricket (*Oecanthus fultoni*) เพราะ stridulation ของสปีชีส์นี้ถูกขับเคลื่อนด้วย thermal physiology เป็นหลัก มากกว่าสัญญาณสังคม
- **field cricket ทั่วไปมี chirp rate ที่แปรผันจาก age และ mating success ด้วย ไม่ใช่แค่อุณหภูมิ** — สนับสนุนโดยตรงว่า chirp-rate/frequency ไม่ได้ถูกกำหนดจากอุณหภูมิอย่างเดียว จึงมี "ส่วนที่เหลือ" (residual signal) ที่อาจสัมพันธ์กับ age/stage ได้ — เป็นเหตุผลเชิงทฤษฎีที่สนับสนุนความเป็นไปได้ของ acoustic stage-classification เมื่อ control อุณหภูมิ/เก็บอุณหภูมิเป็น covariate ไว้ (ตรงกับสถาปัตยกรรมปัจจุบันที่มี DHT sensor logging คู่กับเสียง)
- ใช้ได้เฉพาะช่วง ~13–32°C แม่นยำ ±1-2°F ในสภาวะที่เหมาะสม — เป็นข้อจำกัดที่ต้องระบุถ้าจะอ้างอิง Dolbear's Law ประกอบ pipeline ใดๆ

## 7. Research gap และนัยต่อวิทยานิพนธ์

1. **ไม่มี prior study เรื่อง acoustic growth-stage classification ในจิ้งหรีด** — thesis นี้เป็นงานแรกในพื้นที่นี้เท่าที่สืบค้นได้ (ทั้งใน species classification literature และ farming/decision-support literature)
2. **มีหลักฐานทางสัณฐานวิทยาที่หนักแน่น** (Thakare 1969) ว่า nymph ไม่มีโครงสร้างเปล่งเสียงได้ทางกายภาพ — สนับสนุน scope decision ที่มีอยู่แล้วว่า early-stage "no distinguishable sound" เป็น limitation ที่ยอมรับได้ ไม่ใช่ bug ของ pipeline
3. **มีหลักฐานเชิงปริมาณ** (Miyashita 2017) ว่าแม้ใน adult เพียงอย่างเดียว ก็มี continuous acoustic drift ตามอายุ (peak frequency 4.9→5.8 kHz over ~2 weeks) — ให้ความหวังว่า "young adult" vs "mature adult" (2 ระยะที่ farm ยังไม่ confirm ชื่อ) อาจแยกได้ด้วย spectral feature ธรรมดา ควรตั้งเป็น hypothesis ทดสอบได้ตั้งแต่ EDA แรกที่มีข้อมูลจริง
4. **Methodology ที่ยืมมาใช้ได้ทันที**: MFCC/LFCC feature extraction, ResNet-on-spectrogram หรือ classical ML บน MFCC (Kyalo et al. 2024, MFCC/LFCC fusion paper) เป็น baseline ที่ควรลองก่อนสร้างอะไรซับซ้อนกว่านั้น
5. **Label scarcity เป็นปัญหาร่วมกับ field bioacoustics ทั่วไป** — PULSE framework (2026) ชี้ทางออกที่ใช้ self-supervised pretraining บน field audio ที่ไม่มี label ควรพิจารณาถ้า labeled dataset จาก 1-pond-per-stage เก็บได้จำกัด
6. **Temperature/humidity เป็น covariate ที่มีผลจริงต่อเสียง** (ยืนยันทั้งจาก Dolbear's Law และ Kyalo et al. 2024) — เป็นเหตุผลเชิง literature ที่หนักแน่นขึ้นสำหรับ decision ที่มีอยู่แล้วว่าเก็บ DHT data ไว้เป็น context/covariate ไม่ทิ้ง แม้จะไม่ใช้เป็น classifier input โดยตรง

## 8. สิ่งที่ยังต้องสืบต่อ (open items)

- หา source ต้นทางของ "Adult vs Juvenile binary MFCC classification, accuracy ≥97%" (§4) ให้ชัดว่าทำกับสปีชีส์/taxon ใด — อาจไม่ใช่แมลง
- อ่านฉบับเต็มของ Neiro (2021) staging system เพื่อเทียบ instar numbering กับ 4 stage ของฟาร์ม
- ตรวจสอบว่าสปีชีส์ที่ฟาร์มใช้จริง (ยังไม่ทราบชนิด ตาม [[project-growth-stage-pivot]]) ใกล้เคียง *G. bimaculatus* แค่ไหน — งานส่วนใหญ่ในบทนี้อ้างอิง *G. bimaculatus* เป็นหลัก ถ้าสปีชีส์ฟาร์มต่างออกไป ผลอาจไม่ transfer ตรงๆ
- อ่าน PULSE (arXiv:2606.13236) ฉบับเต็มเพื่อประเมิน semi-supervised architecture ว่าเอามาปรับใช้กับ 4-stage classification ได้จริงหรือไม่

## 9. เอกสารอ้างอิง

ดูรายการฉบับเต็มพร้อม BibTeX ที่ [references.bib](references.bib) ไฟล์ PDF ของเปเปอร์หลัก 4 ฉบับที่เป็น open-access เก็บไว้ที่ [papers/](papers/):
- [neiro2021_staging.pdf](papers/neiro2021_staging.pdf) — staging system
- [miyashita2017_callingsong.pdf](papers/miyashita2017_callingsong.pdf) — calling song maturity
- [kyalo2024_cnn.pdf](papers/kyalo2024_cnn.pdf) — cricket farming decision support CNN
- [faiss2025_insectset459.pdf](papers/faiss2025_insectset459.pdf) — InsectSet459 dataset

ที่เหลือเป็น paywalled/ต้อง institutional access หรือเป็นหน้า HTML ที่ไม่มี standalone PDF (ดู URL ใน references.bib)

1. Thakare, K.Y. (1969). On the Morphogenesis of the Sound Producing Organs and the Skeleto‐Muscular Mechanism of Sound Production in the Indian Field Cricket *Gryllus bimaculatus* Deg. *Acta Zoologica*. https://onlinelibrary.wiley.com/doi/abs/10.1111/j.1463-6395.1969.tb00544.x
2. Neiro, J. (2021). Postembryonic development of the two-spotted field cricket (*Gryllus bimaculatus*): a staging system. bioRxiv. https://www.biorxiv.org/content/10.1101/2021.02.24.432775
3. Miyashita, A. (2017/2020). Calling song maturity in two-spotted cricket, *Gryllus bimaculatus*: its patterns and a possible physical explanation. bioRxiv. https://www.biorxiv.org/content/10.1101/207712
4. Kyalo, H., Tonnang, H.E.Z., Egonyu, J.P., Olukuru, J., Tanga, C.M., Senagi, K. (2024). A convolutional neural network with image and numerical data to improve farming of edible crickets as a source of food—A decision support system. *Frontiers in Artificial Intelligence*, 7:1403593. https://www.frontiersin.org/journals/artificial-intelligence/articles/10.3389/frai.2024.1403593/full
5. Faiß, M., Ghani, B., Stowell, D. (2025). InsectSet459: an open dataset of insect sounds for bioacoustic machine learning. arXiv:2503.15074. https://arxiv.org/abs/2503.15074
6. (Applied Sciences, 2019). Acoustic Classification of Singing Insects Based on MFCC/LFCC Fusion. doi:10.3390/app9194097. https://doi.org/10.3390/app9194097
7. Decoding Insect Song: A Multitask Semisupervised Orthoptera Bioacoustic Classifier (PULSE). (2026). arXiv:2606.13236. https://arxiv.org/pdf/2606.13236
8. Sex and age determination in European lobsters using AI-Enhanced bioacoustics. (2025). arXiv:2511.16848. https://arxiv.org/pdf/2511.16848
9. Dolbear, A.E. (1897). The Cricket as a Thermometer. *The American Naturalist*. Summarized at https://en.wikipedia.org/wiki/Dolbear%27s_law
10. Automated Applications of Acoustics for Stored Product Insect Detection, Monitoring, and Management. (2021). *Insects*, 12(3):259. https://doi.org/10.3390/insects12030259
11. A review of acoustic systems for insect monitoring: From recording technologies to species recognition performance. (2026). *ScienceDirect*. https://www.sciencedirect.com/science/article/pii/S1574954126001391
12. Automated identification of field-recorded songs of four British grasshoppers using bioacoustic signal recognition. *Bioacoustics*. https://www.researchgate.net/publication/8408884
13. Wing movements underlying sound production in calling, rivalry, and courtship songs of the cricket *Gryllus bimaculatus* (DeGeer). *Journal of Insect Physiology*. https://www.sciencedirect.com/science/article/abs/pii/S0022191021001098
14. Sound radiation and wing mechanics in stridulating field crickets (Orthoptera: Gryllidae). (2011). *Journal of Experimental Biology*, 214(12):2105. https://journals.biologists.com/jeb/article/214/12/2105/10304
15. InsectSound1000: An insect sound dataset for deep learning based acoustic insect recognition. (2024). https://www.ncbi.nlm.nih.gov/pmc/articles/PMC11082239/
16. Adaptive representations of sound for automatic insect recognition. (2023). *PLOS Computational Biology*. https://journals.plos.org/ploscompbiol/article?id=10.1371%2Fjournal.pcbi.1011541
17. Machine learning methods for individual acoustic recognition in a species of field cricket. UCT thesis. https://open.uct.ac.za/handle/11427/29619
