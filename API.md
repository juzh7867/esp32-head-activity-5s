# Serial API

波特率 230400，指令以換行結束，大小寫不敏感。

- `API GET`：讀取模型名稱、資料窗、取樣率和四類偏移。
- `API STATUS`：立即輸出狀態。
- `API MODEL`：輸出六個輸入特徵、正規化值、24 個 ReLU 活化值和四個 CNN softmax 分數；韌體亦每次模型更新時主動輸出。
- `API BIAS <LEVEL> <VALUE>`：調整 0–3 類的候選分數，值限 -3 至 3；預設為 0。
- `API CALIBRATE`：靜止約 2 秒以校準陀螺儀；回傳 started、ok、failed 或 unavailable，期間清除資料窗。
- `API RESTART`：清除資料窗並重新初始化 MPU6050。

狀態 JSON 的 `activityLevel` 為 0 靜止、1 低、2 中、3 高；4 為實驗性疑似強烈撞擊警示。當任一軸的舊版名義原始讀值達到 ±3.95，或名義向量大小連續兩筆達 3.5、變化量達 1.8 且前 0.3 秒變化低於 0.9 時，候選警示至少維持 5 秒。此裝置的六面量測顯示名義比例約為實際值兩倍；它不是 CNN、反彈確認或撞擊力道判定，可能誤報或漏報。`valid` 在感測器正常且 CNN 的 10 秒資料窗完整時為 true；疑似撞擊期間即使資料窗尚未完整，也會在感測器正常時為 true。`confidence` 在 0–3 時為目前輸出類別的未校準 CNN softmax 分數，4 時為 `null`。`impactCandidate` 表示目前是否處於此警示期間；感測器失聯時 `valid` 為 false。`ttlMs` 為 1200。

`API CAPTURE START` / `API CAPTURE STOP` 啟動／停止六軸資料串流。`imu_sample.v` 的順序為 ax、ay、az（舊版名義 g，未套用六面校正）與 gx、gy、gz（°/s），為尚未經軟體低通或陀螺儀偏移校正的讀值。`seq`、`fifoDrop`、`serialDrop` 可用來檢查掉樣；`t` 為批次讀取時的裝置毫秒數，不是每筆精確取樣時間。模型每秒更新，活動狀態每 200 ms 回傳。

`headMotion` 為獨立於活動強度的即時旋轉方向：`turn_left`、`turn_right`、`head_down`、`head_up`、`no_motion` 或 `unknown`；`headMotionValid` 表示感測器與 0.2 秒資料窗是否可用。這是根據使用者單次方向參考建立的實驗性角速度比對，不是 CNN、不是持續姿勢或已驗證的分類器。`headMotionScore` 是方向向量相似度而非機率。

活動 CNN 的加速度輸入會套用裝置六面實測的每軸零偏與比例。原始六軸串流與撞擊飽和警示保留原始名義比例，不能直接解讀為已校正的 g。重新校準韌體或更換感測器後應重新量測。

`API POSE UPRIGHT`：正視前方並保持靜止至少 1 秒後執行；`API POSE DOWN`：低頭約 20–45 度並靜止至少 1 秒後執行。回覆為 `pose_calibration`，`status` 為 `ok`、`unstable` 或 `invalid`。`API POSE ZERO` 將相對左右轉角歸零。狀態欄位 `poseValid`、`pitchDeg`、`rollDeg`、`yawDeg` 為姿態估計；無效時角度為 null。左右轉角由陀螺儀積分，沒有磁力計，會漂移。重啟、六軸中斷或重新校準陀螺儀後，須重做兩步校準。
