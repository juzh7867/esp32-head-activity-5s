# 撞擊警示：研究依據與本版限制

- [MPU-6000/6050 Register Map](https://hw101.tbs1.de/mpu6050/doc/MPU-6000-6050-Register-Map.pdf) 定義 FIFO、量程、濾波與取樣率寄存器。本版啟動後回讀主要設定，避免以錯誤的 FIFO 格式或量程解析；寄存器讀回正確不代表相容晶片的物理校正已驗證。
- [CHAMP 頭部加速度研究設計](https://pmc.ncbi.nlm.nih.gov/articles/PMC9652215/) 說明使用同步影像檢查誤報、漏報與缺失資料的重要性。本版提供連續取樣及缺口檢查、紀錄檔雜湊、回放工具，以及人工確認紀錄的步驟；工具不推算準確率。
- [頭部撞擊感測器的影像核對研究](https://pmc.ncbi.nlm.nih.gov/articles/PMC7405551/) 指出峰值門檻不足以可靠區分實際事件與非事件。因此本版沒有宣稱資料集外的分類能力，也沒有以網路文章直接套用新門檻。
- [CHAMP 實驗室驗證](https://link.springer.com/article/10.1007/s10439-022-03066-0) 提及研究設備常使用約 1 kHz 的穿戴式量測與更高取樣的參考設備。此專案的 100 Hz 取樣與約 20 Hz 硬體低通可能失去短時峰值；提高取樣率會改變現有 CNN 的資料窗及撞擊門檻，不能只改設定後宣稱改善。

目前沒有可重現的完整事件資料或獨立測試集，無法計算誤報率、漏報率，也不能驗證辨識效能或評估傷害。實際裝置的 FIFO 吞吐量、相容晶片設定回讀與校正需要實機驗證；使用無佩戴者的頭盔或治具進行測試。

## 2026-12-09：FIFO 滿溢與撞擊測試

- [MPU-6000/6050 Register Map, USER_CTRL](https://www.mouser.com/datasheet/2/306/RM-MPU-60xxA_rev_4-736751.pdf) 指出 FIFO_RESET 應在 FIFO_EN 關閉時觸發。此版先停用 FIFO，檢查重置後的讀數為空，再啟用；期間任何讀寫失敗時重新初始化感測器。
- [MPU-6000/6050 Register Map, INT_STATUS](https://sites.units.it/carrato/didatt/ES_web/part_1a/doc/peripherals/accelerometer-gyro_MPU6050/MPU-6000-Register-Map1.pdf) 說明滿溢狀態與讀取後清除。此版在 FIFO 讀取前後檢查滿溢，避免將可能錯位的資料作為正常樣本；未知被覆寫數量不能由 FIFO 計數準確重建。
- [Head Impact Sensor Triggering Bias](https://pubmed.ncbi.nlm.nih.gov/34622314/) 說明以閾值觸發會造成資料選擇偏差。本版加入人工核對、獨立收集事件的測試清單與回放工具；不能把該研究之數字移植為本裝置的準確率。

程式模擬與韌體編譯不能代替實機、獨立事件及不同安裝方式的測試。`fifo_drop_total` 是系統可知的丟棄數下限，並非滿溢時精確漏樣數。
