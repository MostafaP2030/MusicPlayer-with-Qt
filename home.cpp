#include "home.h"
#include <QProcess>
#include <QThread>
#define c_address 4
#define c_size 5
#define c_artist 2
#define c_length 1
#define c_title 0
#define c_format 3

home* home::address = nullptr;
home* home::single()
{
    if(!address){
        address = new home();
    }
    return address;
}

home::home(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::home )
{
    srand (time(nullptr));
    ui->setupUi(this);
    ui->artist->setText("");
    ui->title->setText("");
    ui->infoMusic->setText("");
    ui->progressBar->setValue(0);
    ui->tableMusic->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->tableMusic->setStyleSheet(R"(
        QTableWidget::item:selected {
        background-color: #d703bf;
        color: black;
        }
    )");
    ui->tableMusic->horizontalHeader()->setStyleSheet(R"(
        QHeaderView::section {
        color: #d703bf;
        font-size: 16px;
        font-weight: bold;
        padding: 6px;
        }
    )");
    currentSingerImage = QPixmap(":/JukeBox/Icon/cover.png");

    ui->moje->setText(""); // Clear any default text

    visualizerTimer = new QTimer(this);
    connect(visualizerTimer, &QTimer::timeout, this, &home::updateVisualizer);
    currentVisualizerColor = QColor::fromRgb(rand() % 236 + 30, rand() % 216 + 40, rand() % 200 + 56);
    ui->moje->installEventFilter(this); // Install event filter on moje label

    // Start the timer when music plays and stop when it stops
    // For now, let's start it always, you can tie it to player->playbackState()


    ui->tableMusic->setEditTriggers(QAbstractItemView::NoEditTriggers);
    player = new QMediaPlayer(this);
    audioOutput = new QAudioOutput(this);
    player->setAudioOutput(audioOutput);
    this->setAttribute(Qt::WA_TranslucentBackground);
    this->showMaximized();
    connect(player, &QMediaPlayer::positionChanged, this, &home::onPositionChanged);
    connect(player, &QMediaPlayer::durationChanged, this, &home::onDurationChanged);
    connect(ui->progressBar, &QSlider::sliderMoved, this, [=](int value){
        player->setPosition(value * 1000); // value is in seconds, position is in ms
    });
    connect(ui->volumeSlider, &QSlider::valueChanged, this, [=](int value){
        if (audioOutput) {
            audioOutput->setVolume(value / 100.0); // QAudioOutput expects 0.0 - 1.0
        }
    });

    connect(player, &QMediaPlayer::playbackStateChanged, this, &home::updatePlayButtonIcon);

    connect(player, &QMediaPlayer::metaDataChanged, this, &home::set_info);

    connect(player, &QMediaPlayer::mediaStatusChanged, this, &home::onMediaStatusChanged);


    connect(player, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState state){
        if (state == QMediaPlayer::PlayingState) {
            visualizerTimer->start(100);
        } else {
            visualizerTimer->stop();
            updateVisualizer(); // Update one last time to show the fixed pattern
        }
    });

    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit,
            this, [this]() {
                player->stop();
                saveUserData(username);
            });

    connect(player, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState){
        sendNetworkPlaybackState();
    });

    connect(ui->progressBar, &QSlider::sliderReleased, this, [this](){
        if (!isRemoteChange && musicNetwork) {
            QJsonObject msg;
            msg["action"] = "seek";
            msg["song_title"] = ui->title->text();
            msg["position"] = player->position();
            if (musicNetwork->isServer())
                musicNetwork->broadcastToClients(msg);
            else
                musicNetwork->sendToServer(msg);
        }
    });

    connect(musicNetwork, &MusicNetwork::clientConnected,
            this, [this](const QString& addr) {
                updateNetworkStatus("Client connected: " + addr);
            });

    connect(musicNetwork, &MusicNetwork::clientDisconnected,
            this, [this](const QString& addr) {
                updateNetworkStatus("Client disconnected: " + addr);
            });

    ui->tab_queue->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->tab_queue->tabBar(), &QTabBar::customContextMenuRequested,
            this, &home::on_queue_tab_right_click);


    ui->tab_playlist->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->tab_playlist->tabBar(), &QTabBar::customContextMenuRequested,
            this, &home::on_playlist_tab_right_click);

    connect(musicNetwork, &MusicNetwork::fileRequestedFromNetwork,
            this, &home::sendFileToNetwork);

    connect(musicNetwork, &MusicNetwork::fileReceivedFromNetwork,
            this, &home::addReceivedFileToTable);

    connect(player, &QMediaPlayer::sourceChanged, this, &home::onSourceChanged);

    // **************  Picture Music  **********************
    QPixmap pix(":/JukeBox/Icon/cover.png");
    ui->moje->setPixmap(pix);
    //*****



    ui->tableMusic->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->tableMusic, &QTableWidget::customContextMenuRequested, this, &home::showContextMenu);
}


home::~home()
{
    delete ui;
    delete player;
    delete audioOutput;
    delete visualizerTimer;
}

void home::extractMetadata(const QString &filePath, int row)
{
    QMediaPlayer tempPlayer;
    tempPlayer.setSource(QUrl::fromLocalFile(filePath));

    QEventLoop loop;
    QObject::connect(&tempPlayer, &QMediaPlayer::metaDataChanged, &loop, &QEventLoop::quit);
    loop.exec();

    QString artist = tempPlayer.metaData().value(QMediaMetaData::AlbumArtist).toString();
    QString title = tempPlayer.metaData().value(QMediaMetaData::Title).toString();
    qint64 duration = tempPlayer.duration();

    if (title.isEmpty()) {
        QFileInfo fileInfo(filePath);
        title = fileInfo.completeBaseName();
    }

    int minutes = duration / 60000;
    int seconds = (duration % 60000) / 1000;
    QString durationStr = QString("%1:%2")
                              .arg(minutes, 2, 10, QChar('0'))
                              .arg(seconds, 2, 10, QChar('0'));


    ui->tableMusic->setItem(row, c_artist, new QTableWidgetItem(artist));
    ui->tableMusic->setItem(row, c_title, new QTableWidgetItem(title));
    ui->tableMusic->setItem(row, c_length, new QTableWidgetItem(durationStr));

}

void home::tab_text(QString name)
{
    ui->tab_playlist->setTabText(0,name);
}

void home::on_addMusic_clicked()
{
    QStringList files = QFileDialog::getOpenFileNames(
        this,
        tr("Select Music Files"),
        QDir::homePath(),
        tr("Audio Files (*.mp3 *.wav)")
        );

    if (!files.isEmpty()) {
        foreach (const QString &filePath, files) {
            bool isDuplicate = false;

            // بررسی اینکه فایل قبلاً اضافه شده یا نه (بر اساس آدرس)
            for (int i = 0; i < ui->tableMusic->rowCount(); ++i) {
                QString existingAddress = ui->tableMusic->item(i, c_address)->text();
                if (filePath == existingAddress) {
                    isDuplicate = true;
                    break;
                }
            }

            if (isDuplicate)
                continue; // رد شدن از فایل تکراری

            QFileInfo fileInfo(filePath);

            QString fileName = fileInfo.completeBaseName();
            QString format = fileInfo.suffix().toUpper();
            QString size = QString::number(fileInfo.size() / (1024.0 * 1024.0), 'f', 2) + "MB";

            int row = ui->tableMusic->rowCount();
            ui->tableMusic->insertRow(row);

            ui->tableMusic->setItem(row, c_address, new QTableWidgetItem(filePath));
            ui->tableMusic->setItem(row, c_format, new QTableWidgetItem(format));
            ui->tableMusic->setItem(row, c_size, new QTableWidgetItem(size));

            extractMetadata(filePath, row);
        }

        ui->tableMusic->resizeColumnsToContents();
    }
}

void home::playMusic(const QString &filePath)
{
    qDebug() << "Attempting to play file:" << filePath;
    QFileInfo info(filePath);
    if (!info.exists() || !info.isFile()) {
        QMessageBox::warning(this, "خطا", "فایل پیدا نشد:\n" + filePath);
        qWarning() << "File does not exist or is not a file:" << filePath;
        return;
    }

    // بررسی اندازه فایل
    if (info.size() < 50 * 1024) {
        QMessageBox::warning(this, "خطا", "فایل صوتی بسیار کوچک است و ممکن است خراب باشد:\n" + filePath);
        qWarning() << "File size too small:" << filePath;
        return;
    }

    // بررسی دسترسی به فایل
    QFile testFile(filePath);
    if (!testFile.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "خطا", "فایل در دسترس نیست:\n" + filePath);
        qWarning() << "File is not accessible:" << filePath;
        return;
    }
    testFile.close();

    // توقف پخش قبلی
    if (player->playbackState() != QMediaPlayer::StoppedState) {
        player->stop();
    }

    // تنظیم منبع و پخش
    QUrl url = QUrl::fromLocalFile(filePath);
    if (!url.isValid()) {
        QMessageBox::warning(this, "خطا", "مسیر فایل معتبر نیست:\n" + url.toString());
        qWarning() << "Invalid file URL:" << url.toString();
        return;
    }

    player->setSource(url);
    player->play();
    updatePlayButtonIcon();

    QPixmap pix = QPixmap::fromImage(extractCoverArtFromMp3(filePath));
    if (pix.isNull())
        currentSingerImage = QPixmap(":/JukeBox/Icon/cover.png");
    else
        currentSingerImage = pix;
}

void home::on_pushButton_4_clicked()
{
    // --- IMPROVEMENT START ---
    if (ui->tableMusic->rowCount() == 0) {
        player->stop();
        ui->artist->setText(""); ui->title->setText("");
        ui->infoMusic->setText(""); ui->progressBar->setValue(0);
        ui->pushButton_4->setIcon(QIcon(":/JukeBox/Icon/1.png")); // Play icon
        // Explicitly clear references to any active playlist/queue
        is_list = false;
        is_queue = false;
        listWidget = nullptr; // Clear the reference
        tabWidget = nullptr;  // Clear the reference
        return; // No music to play
    }
    // --- IMPROVEMENT END ---

    // Ensure state flags and pointers are cleared when playing from tableMusic
    is_list = false;
    is_queue = false;
    listWidget = nullptr; // Explicitly clear the reference
    tabWidget = nullptr;  // Explicitly clear the reference

    int row = ui->tableMusic->currentRow();

    if (row < 0) {
        row = 0;
        ui->tableMusic->selectRow(row);
    }
    // ... rest of the function remains the same
    if (row < 0) return; // Still no valid row

    QString filePath = ui->tableMusic->item(row, c_address)->text();
    switch (player->playbackState()) {
    case QMediaPlayer::PlayingState:
        pauseMusic();
        break;
    case QMediaPlayer::PausedState:
        player->play(); // Continue from pause
        break;
    case QMediaPlayer::StoppedState:
    default:
        playMusic(filePath); // Start new song
        break;
    }

    set_info();
}

void home::on_tableMusic_doubleClicked(const QModelIndex &index)
{
    // --- IMPROVEMENT START ---
    if (ui->tableMusic->rowCount() == 0) {
        player->stop();
        ui->artist->setText(""); ui->title->setText("");
        ui->infoMusic->setText(""); ui->progressBar->setValue(0);
        ui->pushButton_4->setIcon(QIcon(":/JukeBox/Icon/1.png")); // Play icon
        // Explicitly clear references to any active playlist/queue
        is_list = false;
        is_queue = false;
        listWidget = nullptr; // Clear the reference
        tabWidget = nullptr;  // Clear the reference
        return;
    }
    // --- IMPROVEMENT END ---

    is_list = false;
    is_queue = false;
    listWidget = nullptr; // Explicitly clear the reference
    tabWidget = nullptr;  // Explicitly clear the reference

    int row = index.row();
    if (row < 0) return;
    qDebug() << "Before FilePath";
    QString filePath = ui->tableMusic->item(row, c_address)->text();
    qDebug() << "filePath: " << filePath;

    if (player->source().toLocalFile() == filePath) {
        switch (player->playbackState()) {
        case QMediaPlayer::PlayingState:
            pauseMusic();
            break;
        case QMediaPlayer::PausedState:
            player->play();
            break;
        case QMediaPlayer::StoppedState:
        default:
            playMusic(filePath);
            break;
        }
    } else {
        playMusic(filePath); // Play new song
    }

    set_info();
}

void home::stopMusic()
{
    if (player) player->stop();
}

void home::pauseMusic()
{
    if (player) player->pause();
}

void home::onPositionChanged(qint64 position)
{
    // Only update if the user is not dragging
    if (!ui->progressBar->isSliderDown()){
        int minutes = position / 60000;
        int seconds = (position % 60000) / 1000;
        QString durationStr = QString("%1:%2")
                                  .arg(minutes, 2, 10, QChar('0'))
                                  .arg(seconds, 2, 10, QChar('0'));
        ui->label_2->setText(durationStr);
        ui->progressBar->setValue(static_cast<int>(position / 1000));
    }
}

void home::onDurationChanged(qint64 duration)
{
    ui->progressBar->setMaximum(static_cast<int>(duration / 1000));
}

void home::on_valume_clicked(){
    if (!audioOutput) return;

    // Toggle mute
    bool isMuted = audioOutput->isMuted();
    audioOutput->setMuted(!isMuted);

    // Optionally, update the button icon to reflect mute state
    if (isMuted) {
        ui->valume->setIcon(QIcon(":/JukeBox/Icon/11.png")); // Unmuted icon
    } else {
        ui->valume->setIcon(QIcon(":/JukeBox/Icon/12.png"));     // Muted icon (add this to your resources)
    }
}

void home::showContextMenu(const QPoint &pos)
{
    QModelIndex index = ui->tableMusic->indexAt(pos);
    if (!index.isValid() || ui->tableMusic->item(index.row(), index.column()) == nullptr)
        return;

    QMenu menu(this);
    QMenu* add_to_list = menu.addMenu("Add to Playlist");
    QMenu* add_to_queue = menu.addMenu("Add to Queue");
    QAction* delete_from_table = menu.addAction("Delete from Table");

    for (int i = 0; i < ui->tab_playlist->count(); ++i) {
        QString tabName = ui->tab_playlist->tabText(i);
        QAction* action = add_to_list->addAction(tabName);
        action->setData(i);
    }

    for (int i = 0; i < ui->tab_queue->count(); ++i) {
        QString tabName = ui->tab_queue->tabText(i);
        QAction* action = add_to_queue->addAction(tabName);
        action->setData(i);
    }

    QPoint globalPos = ui->tableMusic->viewport()->mapToGlobal(pos);
    QAction *selectedAction = menu.exec(globalPos);

    if (selectedAction && selectedAction->parent() == add_to_list) {
        int tabIndex = selectedAction->data().toInt();

        QStringList itemTextList;
        QList<QTableWidgetSelectionRange> selectedRanges = ui->tableMusic->selectedRanges();

        for (const QTableWidgetSelectionRange& range : selectedRanges) {
            for (int row = range.topRow(); row <= range.bottomRow(); ++row) {
                QString itemText = ui->tableMusic->item(row, c_address)->text();
                itemTextList << itemText;
            }
        }

        if (!itemTextList.isEmpty()) {
            add_to_playlist(tabIndex, itemTextList); // فراخوانی تابع جدید با لیست آهنگ‌ها
        }
    }

    if (selectedAction && selectedAction->parent() == add_to_queue) {

        int tabIndex = selectedAction->data().toInt();

        QStringList itemTextList;
        QList<QTableWidgetSelectionRange> selectedRanges = ui->tableMusic->selectedRanges();

        for (const QTableWidgetSelectionRange& range : selectedRanges) {
            for (int row = range.topRow(); row <= range.bottomRow(); ++row) {
                QString itemText = ui->tableMusic->item(row, c_address)->text();
                itemTextList << itemText;
            }
        }

        if (!itemTextList.isEmpty()) {
            home::add_to_queue(tabIndex, itemTextList);  // تابع جدید با لیست آهنگ‌ها
        }
    }

    if (selectedAction == delete_from_table) {
        delete_music_everywhere();
    }
}

void home::set_info()
{
    QString filePath = player->source().toString(); // The QUrl source of the playing media
    QFileInfo fileInfo(filePath);
    QString fileName = fileInfo.fileName();


    // The existing logic to find and display text metadata remains the same
    for (int i = 0; i < ui->tableMusic->rowCount(); ++i) {
        // Compare "file:///" prefixed path from player source with stored file path
        if ("file:///" + ui->tableMusic->item(i, c_address)->text() == filePath) {
            qDebug() << "in loop";
            QString artist = ui->tableMusic->item(i, c_artist)->text();
            QString title = ui->tableMusic->item(i, c_title)->text();
            QString duration = ui->tableMusic->item(i, c_length)->text();
            QString format = ui->tableMusic->item(i, c_format)->text();
            QString size = ui->tableMusic->item(i, c_size)->text();

            ui->artist->setText(artist);
            ui->title->setText(title);

            QString info = "<br><table border='0' cellspacing='4' cellpadding='4'>"
                            "<tr><td><b>Format:</b></td><td>" + format + "</td></tr>"
                                       "<tr><td><b>Size:</b></td><td>" + size + "</td></tr>"
                                     "<tr><td><b>Length:</b></td><td>" + duration + "</td></tr>"
                                         "</table>";
            ui->infoMusic->setText(info);
            return; // Found the song, so exit the loop
        }
    }
}

void home::on_new_playlist_clicked()
{
    New_playlist *new_list = new New_playlist(this);
    connect(new_list, &New_playlist::new_name, this, &home::creat_list);
    new_list->show();
}

void home::creat_list(const QString &name)
{
    QWidget* newTab = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(newTab);
    QListWidget* listWidget = new QListWidget(newTab);
    listWidget->setObjectName("playlistListWidget"); // این خط را اضافه یا اصلاح کنید
    layout->addWidget(listWidget);
    newTab->setLayout(layout);
    ui->tab_playlist->addTab(newTab, name);
    ui->tab_playlist->setCurrentWidget(newTab);

    listWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(listWidget, &QListWidget::customContextMenuRequested,
            this, &home::on_list_item_right_click);

    // اتصال سیگنال double-click
    connect(listWidget, &QListWidget::itemDoubleClicked, this, &home::play_list_play);

    // اعمال delegate
    listWidget->setItemDelegate(new style_playlistitem(listWidget));
}

void home::add_to_playlist(int tabIndex, const QStringList& itemTextList)
{
    tabWidget = ui->tab_playlist->widget(tabIndex);
    if (!tabWidget) {
        return;
    }

    listWidget = tabWidget->findChild<QListWidget*>();
    if (!listWidget) {
        return;
    }

    disconnect(listWidget, &QListWidget::itemDoubleClicked, this, &home::play_list_play);
    connect(listWidget, &QListWidget::itemDoubleClicked, this, &home::play_list_play);

    listWidget->setItemDelegate(new style_playlistitem(listWidget));

    for (const QString& itemText : itemTextList) {
        // بررسی آهنگ تکراری
        bool isDuplicate = false;
        for (int i = 0; i < listWidget->count(); ++i) {
            QListWidgetItem* existingItem = listWidget->item(i);
            QString existingAddress = existingItem->data(Qt::UserRole + 1).toString();
            if (itemText == existingAddress) {
                isDuplicate = true;
                break;
            }
        }
        if (isDuplicate)
            continue;

        QListWidgetItem* item = new QListWidgetItem();

        // جستجوی اطلاعات آهنگ در جدول اصلی
        for (int i = 0; i < ui->tableMusic->rowCount(); ++i) {
            if (itemText == ui->tableMusic->item(i, c_address)->text()) {
                QString title = ui->tableMusic->item(i, c_title)->text();
                QString format = ui->tableMusic->item(i, c_format)->text();
                QString size = ui->tableMusic->item(i, c_size)->text();
                QString length = ui->tableMusic->item(i, c_length)->text();

                item->setText(title);
                item->setData(Qt::UserRole, format + " :: " + size + ", " + length);
                item->setData(Qt::UserRole + 1, itemText);

                break;
            }
        }

        listWidget->addItem(item);
    }
}

void home::on_pushButton_8_clicked()
{
    player->stop();
    updatePlayButtonIcon(); // Call the helper function
    ui->artist->setText("");
    ui->title->setText("");
    ui->infoMusic->setText("");
    ui->progressBar->setValue(0);
}

int random(int count){
    int temp = rand();
    return temp % count;
}

void home::on_pushButton_5_clicked() // پخش ترک قبلی
{
    // 1. ذخیره موقعیت اسکرول‌بار افقی برای جدول اصلی
    int tableHorizontalScrollPos = ui->tableMusic->horizontalScrollBar()->value();

    // 2. پاک کردن تمام انتخاب‌ها در جدول اصلی
    ui->tableMusic->clearSelection();

    // 3. پاک کردن انتخاب‌ها در تمام پلی‌لیست‌ها
    for (int i = 0; i < ui->tab_playlist->count(); ++i) {
        QWidget* tab = ui->tab_playlist->widget(i);
        if (tab) {
            QListWidget* list = tab->findChild<QListWidget*>();
            if (list) {
                list->clearSelection();
            }
        }
    }

    // 4. پاک کردن انتخاب‌ها در تمام صف‌ها
    for (int i = 0; i < ui->tab_queue->count(); ++i) {
        QWidget* tab = ui->tab_queue->widget(i);
        if (tab) {
            QListWidget* list = tab->findChild<QListWidget*>();
            if (list) {
                list->clearSelection();
            }
        }
    }

    // 5. پخش ترک قبلی
    if (!is_list && !is_queue) { // حالت جدول اصلی
        if (ui->tableMusic->rowCount() == 0) {
            player->stop();
            ui->artist->setText("");
            ui->title->setText("");
            ui->infoMusic->setText("");
            ui->progressBar->setValue(0);
            ui->tableMusic->horizontalScrollBar()->setValue(tableHorizontalScrollPos);
            return;
        }

        int cur_row = ui->tableMusic->currentRow();
        int next_row;
        if (!is_shuffle || (is_shuffle && ui->tableMusic->rowCount() < 2)) {
            next_row = (cur_row <= 0) ? ui->tableMusic->rowCount() - 1 : cur_row - 1; // حلقه به آخر
        } else {
            int r;
            while (ui->tableMusic->rowCount() > 1 && (r = random(ui->tableMusic->rowCount())) == cur_row) {
                // انتخاب ردیف متفاوت
            }
            next_row = r;
        }
        ui->tableMusic->setCurrentCell(next_row, c_address);
        player->stop();
        on_pushButton_4_clicked(); // پخش آهنگ جدید و تنظیم اطلاعات
    } else if (is_list && !is_queue) { // حالت پلی‌لیست
        if (!listWidget || listWidget->count() == 0) {
            ui->tableMusic->horizontalScrollBar()->setValue(tableHorizontalScrollPos);
            return;
        }

        int cur_row = listWidget->currentRow();
        int next_row;
        if (!is_shuffle || (is_shuffle && listWidget->count() < 2)) {
            next_row = (cur_row <= 0) ? listWidget->count() - 1 : cur_row - 1; // حلقه به آخر
        } else {
            int r;
            while (listWidget->count() > 1 && (r = random(listWidget->count())) == cur_row) {
                // انتخاب ردیف متفاوت
            }
            next_row = r;
        }
        listWidget->setCurrentRow(next_row);
        player->stop();
        play_list_play(listWidget->currentItem());
    } else if (is_queue && !is_list) { // حالت صف
        if (!listWidget || listWidget->count() == 0) {
            ui->tableMusic->horizontalScrollBar()->setValue(tableHorizontalScrollPos);
            return;
        }

        int cur_row = listWidget->currentRow();
        if (cur_row < 0) {
            listWidget->setCurrentRow(0);
            cur_row = 0;
        }

        QListWidgetItem* item_to_remove = listWidget->currentItem();
        int next_row;
        if (!is_shuffle || (is_shuffle && listWidget->count() < 2)) {
            next_row = (cur_row <= 0) ? listWidget->count() - 1 : cur_row - 1; // حلقه به آخر
        } else {
            int r;
            while (listWidget->count() > 1 && (r = random(listWidget->count())) == cur_row) {
                // انتخاب ردیف متفاوت
            }
            next_row = r;
        }
        listWidget->setCurrentRow(next_row);
        player->stop();
        QListWidgetItem* next_item = listWidget->currentItem();
        if (next_item) {
            play_queue(next_item);
        } else {
            player->stop();
            ui->artist->setText("");
            ui->title->setText("");
            ui->infoMusic->setText("");
            ui->progressBar->setValue(0);
        }

        if (item_to_remove) {
            int old_row_to_remove = -1;
            for (int i = 0; i < listWidget->count(); ++i) {
                if (listWidget->item(i) == item_to_remove) {
                    old_row_to_remove = i;
                    break;
                }
            }
            if (old_row_to_remove != -1) {
                QListWidgetItem* takenItem = listWidget->takeItem(old_row_to_remove);
                if (takenItem) {
                    delete takenItem;
                }
            }
        }

        if (listWidget->count() == 0) {
            player->stop();
            ui->artist->setText("");
            ui->title->setText("");
            ui->infoMusic->setText("");
            ui->progressBar->setValue(0);

            int currentQueueTabIndex = ui->tab_queue->indexOf(tabWidget);
            if (currentQueueTabIndex != -1) {
                QWidget* widgetToDelete = ui->tab_queue->widget(currentQueueTabIndex);
                ui->tab_queue->removeTab(currentQueueTabIndex);
                if (widgetToDelete) {
                    delete widgetToDelete;
                }
            }
            is_queue = false;
            is_list = false;
            listWidget = nullptr;
            tabWidget = nullptr;
        }
    }

    // 6. بازگرداندن موقعیت اسکرول‌بار افقی جدول
    ui->tableMusic->horizontalScrollBar()->setValue(tableHorizontalScrollPos);
}

void home::on_pushButton_9_clicked() // پخش ترک بعدی
{
    // 1. ذخیره موقعیت اسکرول‌بار افقی برای جدول اصلی
    int tableHorizontalScrollPos = ui->tableMusic->horizontalScrollBar()->value();

    // 2. پاک کردن تمام انتخاب‌ها در جدول اصلی
    ui->tableMusic->clearSelection();

    // 3. پاک کردن انتخاب‌ها در تمام پلی‌لیست‌ها
    for (int i = 0; i < ui->tab_playlist->count(); ++i) {
        QWidget* tab = ui->tab_playlist->widget(i);
        if (tab) {
            QListWidget* list = tab->findChild<QListWidget*>();
            if (list) {
                list->clearSelection();
            }
        }
    }

    // 4. پاک کردن انتخاب‌ها در تمام صف‌ها
    for (int i = 0; i < ui->tab_queue->count(); ++i) {
        QWidget* tab = ui->tab_queue->widget(i);
        if (tab) {
            QListWidget* list = tab->findChild<QListWidget*>();
            if (list) {
                list->clearSelection();
            }
        }
    }

    // 5. پخش ترک بعدی
    if (!is_list && !is_queue) { // حالت جدول اصلی
        if (ui->tableMusic->rowCount() == 0) {
            player->stop();
            ui->artist->setText("");
            ui->title->setText("");
            ui->infoMusic->setText("");
            ui->progressBar->setValue(0);
            ui->tableMusic->horizontalScrollBar()->setValue(tableHorizontalScrollPos);
            return;
        }

        int cur_row = ui->tableMusic->currentRow();
        int next_row;
        if (!is_shuffle || (is_shuffle && ui->tableMusic->rowCount() < 2)) {
            next_row = (cur_row >= ui->tableMusic->rowCount() - 1) ? 0 : cur_row + 1; // حلقه به ابتدا
        } else {
            int r;
            while (ui->tableMusic->rowCount() > 1 && (r = random(ui->tableMusic->rowCount())) == cur_row) {
                // انتخاب ردیف متفاوت
            }
            next_row = r;
        }
        ui->tableMusic->setCurrentCell(next_row, c_address);
        player->stop();
        on_pushButton_4_clicked(); // پخش آهنگ جدید و تنظیم اطلاعات
    } else if (is_list && !is_queue) { // حالت پلی‌لیست
        if (!listWidget || listWidget->count() == 0) {
            ui->tableMusic->horizontalScrollBar()->setValue(tableHorizontalScrollPos);
            return;
        }

        int cur_row = listWidget->currentRow();
        int next_row;
        if (!is_shuffle || (is_shuffle && listWidget->count() < 2)) {
            next_row = (cur_row >= listWidget->count() - 1) ? 0 : cur_row + 1; // حلقه به ابتدا
        } else {
            int r;
            while (listWidget->count() > 1 && (r = random(listWidget->count())) == cur_row) {
                // انتخاب ردیف متفاوت
            }
            next_row = r;
        }
        listWidget->setCurrentRow(next_row);
        player->stop();
        play_list_play(listWidget->currentItem());
    } else if (is_queue && !is_list) { // حالت صف
        if (!listWidget || listWidget->count() == 0) {
            ui->tableMusic->horizontalScrollBar()->setValue(tableHorizontalScrollPos);
            return;
        }

        int cur_row = listWidget->currentRow();
        if (cur_row < 0) {
            listWidget->setCurrentRow(0);
            cur_row = 0;
        }

        QListWidgetItem* item_to_remove = listWidget->currentItem();
        int next_row;
        if (!is_shuffle || (is_shuffle && listWidget->count() < 2)) {
            next_row = (cur_row >= listWidget->count() - 1) ? 0 : cur_row + 1; // حلقه به ابتدا
        } else {
            int r;
            while (listWidget->count() > 1 && (r = random(listWidget->count())) == cur_row) {
                // انتخاب ردیف متفاوت
            }
            next_row = r;
        }
        listWidget->setCurrentRow(next_row);
        player->stop();
        QListWidgetItem* next_item = listWidget->currentItem();
        if (next_item) {
            play_queue(next_item);
        } else {
            player->stop();
            ui->artist->setText("");
            ui->title->setText("");
            ui->infoMusic->setText("");
            ui->progressBar->setValue(0);
        }

        if (item_to_remove) {
            int old_row_to_remove = -1;
            for (int i = 0; i < listWidget->count(); ++i) {
                if (listWidget->item(i) == item_to_remove) {
                    old_row_to_remove = i;
                    break;
                }
            }
            if (old_row_to_remove != -1) {
                QListWidgetItem* takenItem = listWidget->takeItem(old_row_to_remove);
                if (takenItem) {
                    delete takenItem;
                }
            }
        }

        if (listWidget->count() == 0) {
            player->stop();
            ui->artist->setText("");
            ui->title->setText("");
            ui->infoMusic->setText("");
            ui->progressBar->setValue(0);

            int currentQueueTabIndex = ui->tab_queue->indexOf(tabWidget);
            if (currentQueueTabIndex != -1) {
                QWidget* widgetToDelete = ui->tab_queue->widget(currentQueueTabIndex);
                ui->tab_queue->removeTab(currentQueueTabIndex);
                if (widgetToDelete) {
                    delete widgetToDelete;
                }
            }
            is_queue = false;
            is_list = false;
            listWidget = nullptr;
            tabWidget = nullptr;
        }
    }

    // 6. بازگرداندن موقعیت اسکرول‌بار افقی جدول
    ui->tableMusic->horizontalScrollBar()->setValue(tableHorizontalScrollPos);
}

void home::play_list_play(QListWidgetItem* item)
{
    if (!item) {
        player->stop();
        updatePlayButtonIcon();
        ui->artist->setText("");
        ui->title->setText("");
        ui->infoMusic->setText("");
        ui->progressBar->setValue(0);
        return;
    }

    // تنظیم حالت‌ها قبل از پخش
    is_queue = false;
    is_list = true;
    listWidget = item->listWidget();
    if (listWidget) {
        tabWidget = listWidget->parentWidget();
        if (tabWidget) {
            int tabIndex = ui->tab_playlist->indexOf(tabWidget);
            if (tabIndex != -1) {
                ui->tab_playlist->setCurrentIndex(tabIndex);
            }
        }
    }

    QString filePath = item->data(Qt::UserRole + 1).toString();
    playMusic(filePath); // پخش آهنگ


    set_info();
    qDebug() << "Playing from playlist, file:" << filePath;
}

void home::on_pushButton_7_clicked()
{
    if (is_shuffle) {
        is_shuffle = false;
        ui->pushButton_7->setIcon(QIcon(":/JukeBox/Icon/30.png"));
    }
    else {
        is_shuffle = true;
        ui->pushButton_7->setIcon(QIcon(":/JukeBox/Icon/16.png"));
    }
}

void home::on_pushButton_clicked()
{
    New_queue* queue = new New_queue(this);
    connect(queue, &New_queue::new_name, this, &home::creat_queue);
    queue->show();
}

void home::creat_queue(const QString &name)
{
    QWidget* newTab = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(newTab);
    QListWidget* listWidget = new QListWidget(newTab);
    listWidget->setObjectName("queueListWidget"); // این خط را اضافه یا اصلاح کنید (یا همان "playlistListWidget" اگر می‌خواهید یکسان باشند)
    layout->addWidget(listWidget);
    newTab->setLayout(layout);
    ui->tab_queue->addTab(newTab, name);
    ui->tab_queue->setCurrentWidget(newTab);

    listWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(listWidget, &QListWidget::customContextMenuRequested,
            this, &home::on_list_item_right_click);

    // اتصال سیگنال double-click
    connect(listWidget, &QListWidget::itemDoubleClicked, this, &home::play_queue);

    // اعمال delegate
    listWidget->setItemDelegate(new style_playlistitem(listWidget));
}

void home::add_to_queue(int tabIndex, const QStringList& itemTextList)
{
    tabWidget = ui->tab_queue->widget(tabIndex);
    if (!tabWidget) {
        return;
    }

    listWidget = tabWidget->findChild<QListWidget*>();
    if (!listWidget) {
        return;
    }

    disconnect(listWidget, &QListWidget::itemDoubleClicked, this, &home::play_queue);
    connect(listWidget, &QListWidget::itemDoubleClicked, this, &home::play_queue);

    listWidget->setItemDelegate(new style_playlistitem(listWidget));

    for (const QString& itemText : itemTextList) {
        // بررسی تکراری بودن
        bool isDuplicate = false;
        for (int i = 0; i < listWidget->count(); ++i) {
            QListWidgetItem* existingItem = listWidget->item(i);
            QString existingAddress = existingItem->data(Qt::UserRole + 1).toString();
            if (itemText == existingAddress) {
                isDuplicate = true;
                break;
            }
        }

        if (isDuplicate)
            continue;

        QListWidgetItem* item = new QListWidgetItem();

        // جستجوی اطلاعات آهنگ در جدول اصلی
        for (int i = 0; i < ui->tableMusic->rowCount(); ++i) {
            if (itemText == ui->tableMusic->item(i, c_address)->text()) {
                QString title = ui->tableMusic->item(i, c_title)->text();
                QString format = ui->tableMusic->item(i, c_format)->text();
                QString size = ui->tableMusic->item(i, c_size)->text();
                QString length = ui->tableMusic->item(i, c_length)->text();

                item->setText(title);
                item->setData(Qt::UserRole, format + " :: " + size + ", " + length);
                item->setData(Qt::UserRole + 1, itemText);
                break;
            }
        }

        listWidget->addItem(item);
    }
}

void home::play_queue(QListWidgetItem* item)
{
    if (!item) {
        player->stop();
        updatePlayButtonIcon();
        ui->artist->setText("");
        ui->title->setText("");
        ui->infoMusic->setText("");
        ui->progressBar->setValue(0);
        return;
    }

    // تنظیم حالت‌ها قبل از پخش
    is_queue = true;
    is_list = false;
    listWidget = item->listWidget();
    if (listWidget) {
        tabWidget = listWidget->parentWidget();
        if (tabWidget) {
            int tabIndex = ui->tab_queue->indexOf(tabWidget);
            if (tabIndex != -1) {
                ui->tab_queue->setCurrentIndex(tabIndex);
            }
        }
    }

    QString filePath = item->data(Qt::UserRole + 1).toString();
    playMusic(filePath); // پخش آهنگ


    set_info();
    qDebug() << "Playing from queue, file:" << filePath;
}

void home::updatePlayButtonIcon()
{
    if (player->playbackState() == QMediaPlayer::PlayingState) {
        ui->pushButton_4->setIcon(QIcon(":/JukeBox/Icon/3.png")); // Pause icon
    } else {
        ui->pushButton_4->setIcon(QIcon(":/JukeBox/Icon/1.png")); // Play icon
    }
}

void home::set_username(QString un)
{
    username = un;
}

// In home.cpp
void home::onMediaStatusChanged(QMediaPlayer::MediaStatus status)
{
    if (status == QMediaPlayer::EndOfMedia) {
        qDebug() << "End of Media detected. Repeat mode: " << repeat;

        switch (repeat) {
        case disable: // Disable (default): Stop playback
            player->stop();
            // Clear info and reset UI
            ui->artist->setText("");
            ui->title->setText("");
            ui->infoMusic->setText("");
            ui->progressBar->setValue(0);
            updatePlayButtonIcon(); // Ensure play button shows 'play'
            break;
        case once: // Once: Replay the current song
            player->play(); // Will restart from the beginning
            break;
        case list: // List: Play the next song in the current list/queue
            // This is where you call your 'next song' logic
            if (is_list) { // Currently playing from a playlist
                if (listWidget && listWidget->count() > 0) {
                    int currentRow = listWidget->currentRow();
                    int nextRow;

                    if (!is_shuffle || (is_shuffle && listWidget->count() < 2)) {
                        nextRow = (currentRow >= listWidget->count() - 1) ? 0 : currentRow + 1;
                    } else {
                        int r;
                        while (listWidget->count() > 1 && (r = random(listWidget->count())) == currentRow) {
                            // انتخاب ردیف متفاوت
                        }
                        nextRow = r;
                    }
                    listWidget->setCurrentRow(nextRow);
                    play_list_play(listWidget->currentItem());
                } else {
                    // No more items in playlist, or list is empty, stop
                    player->stop();
                    ui->artist->setText(""); ui->title->setText("");
                    ui->infoMusic->setText(""); ui->progressBar->setValue(0);
                    updatePlayButtonIcon();
                }
            } else if (is_queue) { // Currently playing from a queue
                if (listWidget && listWidget->count() > 0) {
                    QListWidgetItem* item_to_remove = listWidget->currentItem();
                    int currentRow = listWidget->currentRow();

                    // Remove the finished song from the queue (as it's played)
                    if (item_to_remove) {
                        int old_row_to_remove = -1;
                        for (int i = 0; i < listWidget->count(); ++i) {
                            if (listWidget->item(i) == item_to_remove) {
                                old_row_to_remove = i;
                                break;
                            }
                        }
                        if (old_row_to_remove != -1) {
                            QListWidgetItem* takenItem = listWidget->takeItem(old_row_to_remove);
                            if (takenItem) {
                                delete takenItem;
                            }
                        }
                    }

                    // After removing, get the next item (which will be at the current row if previous was deleted)
                    if (listWidget->count() > 0) {
                        // If the list is not empty, ensure a valid row is selected for next play
                        // If the last item was removed and no loop-back, set current row to 0
                        if (currentRow >= listWidget->count()) { // If the last item was played and removed
                            listWidget->setCurrentRow(0);
                        } else { // Otherwise, the next item is now at the current index
                            listWidget->setCurrentRow(currentRow);
                        }
                        play_queue(listWidget->currentItem());
                    } else {
                        // Queue is now empty, clean up and stop
                        player->stop();
                        ui->artist->setText(""); ui->title->setText("");
                        ui->infoMusic->setText(""); ui->progressBar->setValue(0);
                        updatePlayButtonIcon();

                        // Remove the empty queue tab
                        int currentQueueTabIndex = ui->tab_queue->indexOf(tabWidget);
                        if (currentQueueTabIndex != -1) {
                            QWidget* widgetToDelete = ui->tab_queue->widget(currentQueueTabIndex);
                            ui->tab_queue->removeTab(currentQueueTabIndex);
                            if (widgetToDelete) {
                                delete widgetToDelete;
                            }
                        }
                        is_queue = false; // Transition out of queue mode
                        listWidget = nullptr; // Clear references
                        tabWidget = nullptr;  // Clear references
                    }
                } else {
                    // Queue is empty, stop
                    player->stop();
                    ui->artist->setText(""); ui->title->setText("");
                    ui->infoMusic->setText(""); ui->progressBar->setValue(0);
                    updatePlayButtonIcon();
                }
            } else { // Playing from main table
                if (ui->tableMusic->rowCount() > 0) {
                    int currentRow = ui->tableMusic->currentRow();
                    int nextRow = (currentRow >= ui->tableMusic->rowCount() - 1) ? 0 : currentRow + 1;
                    ui->tableMusic->setCurrentCell(nextRow, ui->tableMusic->currentColumn());
                    playMusic(ui->tableMusic->item(nextRow, c_address)->text());
                } else {
                    // No more items in main table, stop
                    player->stop();
                    ui->artist->setText(""); ui->title->setText("");
                    ui->infoMusic->setText(""); ui->progressBar->setValue(0);
                    updatePlayButtonIcon();
                }
            }
            break;
        }
    }
}

void home::on_pushButton_6_clicked()
{
    if (repeat == disable){
        repeat = once;
        ui->pushButton_6->setIcon(QIcon(":/JukeBox/Icon/26.png"));
        return;
    }
    else if (repeat == once){
        repeat = list;
        ui->pushButton_6->setIcon(QIcon(":/JukeBox/Icon/27.png"));
        return;
    }
    else if (repeat == list){
        repeat = disable;
        ui->pushButton_6->setIcon(QIcon(":/JukeBox/Icon/28.png"));
        return;
    }
}

void home::updateVisualizer()
{
    QSize labelSize = ui->moje->size();
    if (labelSize.isEmpty()) return;

    // حالت نمایش کاور آهنگ
    if (status == cover) {
        ui->moje->setPixmap(currentSingerImage);
        return;
    }

    QPixmap pixmap(labelSize);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);

    if (player->playbackState() == QMediaPlayer::PlayingState) {
        switch (status) {
        case v1:
            drawVisualizerV1(painter, labelSize);
            break;
        case v2:
            drawVisualizerV2(painter, labelSize);
            break;
        case v3:
            drawVisualizerV3(painter, labelSize);
            break;
        }
    } else {
        // حالت غیرپخش (نمایش ثابت)
        switch (status) {
        case v1:
            drawStaticVisualizerV1(painter, labelSize);
            break;
        case v2:
            drawStaticVisualizerV2(painter, labelSize);
            break;
        case v3:
            drawStaticVisualizerV3(painter, labelSize);
            break;
        }
    }

    ui->moje->setPixmap(pixmap);
}

// ویژوالایزر نوع 1 (میله‌های عمودی)
void home::drawVisualizerV1(QPainter& painter, const QSize& size)
{
    QPen pen(currentVisualizerColor);
    pen.setWidth(2);
    painter.setPen(pen);

    int barWidth = size.width() / visualizerBarCount;
    if (barWidth == 0) barWidth = 1;

    for (int i = 0; i < visualizerBarCount; ++i) {
        int barHeight = rand() % visualizerMaxHeight + 1;
        int x = i * barWidth + (barWidth / 2);
        painter.drawLine(x, size.height(), x, size.height() - barHeight);
    }
}

// ویژوالایزر نوع 2 (موج سینوسی)
void home::drawVisualizerV2(QPainter& painter, const QSize& size)
{
    QPen pen(currentVisualizerColor);
    pen.setWidth(2);
    painter.setPen(pen);

    int barWidth = size.width() / visualizerBarCount;
    if (barWidth == 0) barWidth = 1;

    QVector<QPoint> topWave;
    QVector<QPoint> bottomWave;
    int centerY = size.height() / 2;
    int numPoints = size.width();
    QVector<double> noise(numPoints);

    // 1. تولید مقدار تصادفی اولیه (شبه نویز)
    for (int i = 0; i < numPoints; ++i) {
        noise[i] = (rand() % 100) / 100.0;
    }

    // 2. صاف‌سازی (moving average)
    QVector<double> smoothNoise(numPoints);
    for (int i = 1; i < numPoints - 1; ++i) {
        smoothNoise[i] = (noise[i - 1] + noise[i] + noise[i + 1]) / 3.0;
    }
    smoothNoise[0] = (noise[0] + noise[1]) / 2.0;
    smoothNoise[numPoints - 1] = (noise[numPoints - 2] + noise[numPoints - 1]) / 2.0;

    // 3. تبدیل به نقاط گرافیکی
    for (int i = 0; i < numPoints; ++i) {
        double x = (double)i;
        double amplitude = visualizerMaxHeight * 0.4 * smoothNoise[i]; // مقیاس‌دهی دامنه
        int yTop = centerY - amplitude;
        int yBottom = centerY + amplitude;

        topWave.append(QPoint(x, yTop));
        bottomWave.append(QPoint(x, yBottom));
    }

    // 4. رسم
    if (topWave.size() > 1)
        painter.drawPolyline(topWave.data(), topWave.size());
    if (bottomWave.size() > 1)
        painter.drawPolyline(bottomWave.data(), bottomWave.size());

}

// ویژوالایزر نوع 3 (دایره‌ای با موج)
void home::drawVisualizerV3(QPainter& painter, const QSize& size)
{
    const int numPoints = 180;
    const qreal baseAmplitude = 25.0;
    const qreal maxAmplitudeVariation = 120.0;
    static QVector<qreal> amplitudes(numPoints);

    static bool initialized = false;
    if (!initialized) {
        // Initialization of amplitudes - it should be done once
        // QRandomGenerator::global()->generateDouble() - 0.5) * maxAmplitudeVariation;
        // This line can be simplified to just a random value within the range
        for (int i = 0; i < numPoints; ++i) {
            amplitudes[i] = (qreal)QRandomGenerator::global()->generateDouble() * maxAmplitudeVariation - (maxAmplitudeVariation / 2.0);
        }
        initialized = true;
    }

    // Update amplitudes
    qreal amplitudeChangeSpeed = 0.1;
    for (int i = 0; i < numPoints; ++i) {
        qreal targetAmplitude = (qreal)QRandomGenerator::global()->generateDouble() * maxAmplitudeVariation - (maxAmplitudeVariation / 2.0);
        amplitudes[i] += (targetAmplitude - amplitudes[i]) * amplitudeChangeSpeed;
    }

    QPointF center(size.width() / 2.0, size.height() / 2.0);
    qreal baseRadius = qMin(size.width(), size.height()) / 3.0;

    // Draw singer image or default circle
    if (!currentSingerImage.isNull()) {
        QPainterPath circlePath;
        circlePath.addEllipse(center, baseRadius, baseRadius);
        painter.setClipPath(circlePath);

        qreal imageSize = baseRadius * 2.2; // Note: this was 2.3 in static, now 2.2. Keep as 2.2 as per your code.
        // ۱. اطمینان از مرکزیت imageRect: (این بخش در پاسخ قبلی نیز اصلاح شد)
        QRectF imageRect(center.x() - (imageSize / 2.0), center.y() - (imageSize / 2.0), imageSize, imageSize);

        // ۲. عکس را با KeepAspectRatioByExpanding اسکیل می‌کنیم.
        // این عکس اسکیل‌شده ممکن است بزرگتر از imageRect باشد.
        QPixmap scaledSingerImage = currentSingerImage.scaled(
            imageRect.size().toSize(),
            Qt::KeepAspectRatioByExpanding,
            Qt::SmoothTransformation
            );

        // ۳. محاسبه sourceRect برای گرفتن قسمت مرکزی عکس اسکیل‌شده
        QRect sourceRect(0, 0, scaledSingerImage.width(), scaledSingerImage.height());

        // اگر عرض عکس اسکیل‌شده از عرض ناحیه مقصد بزرگتر بود، آن را از مرکز برش می‌دهیم
        if (scaledSingerImage.width() > imageRect.width()) {
            sourceRect.setX((scaledSingerImage.width() - imageRect.width()) / 2);
            sourceRect.setWidth(imageRect.width());
        }
        // اگر ارتفاع عکس اسکیل‌شده از ارتفاع ناحیه مقصد بزرگتر بود، آن را از مرکز برش می‌دهیم
        if (scaledSingerImage.height() > imageRect.height()) {
            sourceRect.setY((scaledSingerImage.height() - imageRect.height()) / 2);
            sourceRect.setHeight(imageRect.height());
        }

        // ۴. رسم عکس اسکیل‌شده با استفاده از sourceRect برای نمایش قسمت مرکزی
        painter.drawPixmap(imageRect.toRect(), scaledSingerImage, sourceRect);

        painter.setClipping(false); // مهم: پس از رسم، clipping را غیرفعال کنید
    } else {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(20, 20, 20));
        painter.drawEllipse(center, baseRadius, baseRadius);
    }

    // Draw wave
    QPainterPath wavePath;
    // QColor neonColor(0, 191, 255); // This variable is not used if currentVisualizerColor is used for pen
    QPen neonPen(currentVisualizerColor, 2); // Using currentVisualizerColor as per previous discussion
    neonPen.setCapStyle(Qt::RoundCap);
    painter.setPen(neonPen);
    painter.setBrush(Qt::NoBrush);

    qreal waveCenterRadius = baseRadius + baseAmplitude;
    for (int i = 0; i < numPoints; ++i) {
        qreal angle = (qreal)i / numPoints * 360.0;
        // Make sure radius doesn't go below baseRadius for drawing points
        qreal radius = qMax(baseRadius, waveCenterRadius + amplitudes[i]);
        qreal x = center.x() + radius * qCos(qDegreesToRadians(angle));
        qreal y = center.y() + radius * qSin(qDegreesToRadians(angle));
        if (i == 0) wavePath.moveTo(x, y);
        else wavePath.lineTo(x, y);
    }
    wavePath.closeSubpath();
    painter.drawPath(wavePath);

    // Glow effect
    auto drawGlow = [&](QColor baseCol, int alpha, qreal thickness) {
        QColor glowCol = baseCol.lighter(150);
        glowCol.setAlpha(alpha);
        QPen glowPen(glowCol, thickness);
        glowPen.setCapStyle(Qt::RoundCap);
        painter.setPen(glowPen);
        painter.drawPath(wavePath);
    };
    // Using currentVisualizerColor for glow effect for consistency
    drawGlow(currentVisualizerColor, 50, 4);
    drawGlow(currentVisualizerColor, 20, 6);
}

// حالت‌های ثابت (وقتی موسیقی پخش نمی‌شود)
void home::drawStaticVisualizerV1(QPainter& painter, const QSize& size)
{
    QPen pen(currentVisualizerColor);
    pen.setWidth(2);
    painter.setPen(pen);

    int barWidth = size.width() / visualizerBarCount;
    if (barWidth == 0) barWidth = 1;
    int fixedHeight = visualizerMaxHeight / 3;

    for (int i = 0; i < visualizerBarCount; ++i) {
        int x = i * barWidth + (barWidth / 2);
        painter.drawLine(x, size.height(), x, size.height() - fixedHeight);
    }
}

void home::drawStaticVisualizerV2(QPainter& painter, const QSize& size)
{
    QPen pen(currentVisualizerColor);
    pen.setWidth(2);
    painter.setPen(pen);

    int centerY = size.height() / 2;
    int barSpacing = 3; // فاصله بین میله‌ها
    int barWidth = 2;
    int numBars = size.width() / (barWidth + barSpacing);

    for (int i = 0; i < numBars; ++i) {
        int x = i * (barWidth + barSpacing);
        int barHeight = rand() % (visualizerMaxHeight / 2) - 10; // ارتفاع متغیر

        int yTop = centerY - barHeight;
        int yBottom = centerY + barHeight;

        painter.drawLine(x, yTop, x, yBottom); // از بالا به پایین
    }
}

void home::drawStaticVisualizerV3(QPainter& painter, const QSize& size)
{
    QPointF center(size.width() / 2.0, size.height() / 2.0);
    qreal baseRadius = qMin(size.width(), size.height()) / 3.0;
    qreal outerRadius = baseRadius + 25.0; // شعاع دایره رنگی دور تصویر

    // رسم تصویر خواننده یا دایره پیش‌فرض
    if (!currentSingerImage.isNull()) {
        QPainterPath circlePath;
        circlePath.addEllipse(center, baseRadius, baseRadius);
        painter.setClipPath(circlePath);

        qreal imageSize = baseRadius * 2.3;
        // ۱. اطمینان از مرکزیت imageRect: (این بخش در پاسخ قبلی نیز اصلاح شد)
        QRectF imageRect(center.x() - (imageSize / 2.0), center.y() - (imageSize / 2.0), imageSize, imageSize);

        // ۲. عکس را با KeepAspectRatioByExpanding اسکیل می‌کنیم.
        // این عکس اسکیل‌شده ممکن است بزرگتر از imageRect باشد.
        QPixmap scaledSingerImage = currentSingerImage.scaled(
            imageRect.size().toSize(),
            Qt::KeepAspectRatioByExpanding,
            Qt::SmoothTransformation
            );

        // ۳. محاسبه sourceRect برای گرفتن قسمت مرکزی عکس اسکیل‌شده
        QRect sourceRect(0, 0, scaledSingerImage.width(), scaledSingerImage.height());

        // اگر عرض عکس اسکیل‌شده از عرض ناحیه مقصد بزرگتر بود، آن را از مرکز برش می‌دهیم
        if (scaledSingerImage.width() > imageRect.width()) {
            sourceRect.setX((scaledSingerImage.width() - imageRect.width()) / 2);
            sourceRect.setWidth(imageRect.width());
        }
        // اگر ارتفاع عکس اسکیل‌شده از ارتفاع ناحیه مقصد بزرگتر بود، آن را از مرکز برش می‌دهیم
        if (scaledSingerImage.height() > imageRect.height()) {
            sourceRect.setY((scaledSingerImage.height() - imageRect.height()) / 2);
            sourceRect.setHeight(imageRect.height());
        }

        // ۴. رسم عکس اسکیل‌شده با استفاده از sourceRect برای نمایش قسمت مرکزی
        painter.drawPixmap(imageRect.toRect(), scaledSingerImage, sourceRect);

        painter.setClipping(false); // مهم: پس از رسم، clipping را غیرفعال کنید
    } else {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(20, 20, 20));
        painter.drawEllipse(center, baseRadius, baseRadius);
    }

    // رسم دایره رنگی ساده دور تصویر
    painter.setPen(QPen(currentVisualizerColor, 3));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(center, outerRadius, outerRadius);

    QPen glowPen(currentVisualizerColor.lighter(), 1);
    painter.setPen(glowPen);
    painter.drawEllipse(center, outerRadius + 2, outerRadius + 2);
}

void home::on_moje_clicked()
{
    if (status == v3)
        status = cover;
    else
        status = static_cast<pic>(status + 1);

    updateVisualizer();
}

bool home::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == ui->moje && event->type() == QEvent::MouseButtonPress) {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton) {
            on_moje_clicked();
            return true;
        }
    }
    return QMainWindow::eventFilter(obj, event);
}

void home::saveUserData(const QString& username)
{
    if (username.isEmpty()) {
        qDebug() << "Cannot save data: Username is empty.";
        QMessageBox::warning(this, "خطا در ذخیره", "نام کاربری وارد نشده است.");
        return;
    }

    QJsonObject userData;
    userData["username"] = username;

    // ذخیده table_music
    QJsonArray musicTableFilePathsArray;
    if (ui->tableMusic) { // اطمینان از اینکه music_table وجود دارد
        for (int row = 0; row < ui->tableMusic->rowCount(); ++row) {
            // فرض می‌کنیم که آدرس فایل در ستون 0 (اولین ستون) است.
            QTableWidgetItem* filePathItem = ui->tableMusic->item(row, c_address); // ستون آدرس فایل

            if (filePathItem) {
                musicTableFilePathsArray.append(filePathItem->text());
            }
        }
    }
    // آدرس‌های فایل را با کلید "music_file_paths" در JSON اصلی ذخیره می‌کنیم
    userData["music_file_paths"] = musicTableFilePathsArray;
    // --- پایان ذخیره اطلاعات QTableWidget music_table ---


    // ذخیره پلی‌لیست‌ها
    QJsonArray playlistsArray;
    for (int i = 0; i < ui->tab_playlist->count(); ++i) {
        QJsonObject playlistObject;
        QString tabName = ui->tab_playlist->tabText(i);
        playlistObject["name"] = tabName;

        QWidget* tabWidget = ui->tab_playlist->widget(i);
        // اینجا باید مطمئن شوید که QListWidget شما objectName مناسبی دارد
        QListWidget* listWidget = tabWidget->findChild<QListWidget*>("playlistListWidget"); // فرض شده objectName برای QListWidgetها "playlistListWidget" است
        if (listWidget) {
            QJsonArray musicFilesArray;
            for (int j = 0; j < listWidget->count(); ++j) {
                QListWidgetItem* item = listWidget->item(j);
                QString filePath = item->data(Qt::UserRole + 1).toString(); // مسیر فایل را از Qt::UserRole + 1 می‌خواند
                musicFilesArray.append(filePath);
            }
            playlistObject["musicFiles"] = musicFilesArray;
        }
        playlistsArray.append(playlistObject);
    }
    userData["playlists"] = playlistsArray;

    // ذخیره صف‌های پخش
    QJsonArray queuesArray;
    for (int i = 0; i < ui->tab_queue->count(); ++i) {
        QJsonObject queueObject;
        QString tabName = ui->tab_queue->tabText(i);
        queueObject["name"] = tabName;

        QWidget* tabWidget = ui->tab_queue->widget(i);
        // اینجا هم باید مطمئن شوید که QListWidget شما objectName مناسبی دارد
        QListWidget* listWidget = tabWidget->findChild<QListWidget*>("queueListWidget"); // فرض شده objectName برای QListWidgetهای صف "queueListWidget" است. یا همان "playlistListWidget" اگر منطق یکسان است.
        if (listWidget) {
            QJsonArray musicFilesArray;
            for (int j = 0; j < listWidget->count(); ++j) {
                QListWidgetItem* item = listWidget->item(j);
                QString filePath = item->data(Qt::UserRole + 1).toString();
                musicFilesArray.append(filePath);
            }
            queueObject["musicFiles"] = musicFilesArray;
        }
        queuesArray.append(queueObject);
    }
    userData["queues"] = queuesArray;

    QJsonDocument saveDoc(userData);

    // تعیین مسیر ذخیره فایل (مسیر استاندارد برای داده‌های برنامه)
    QString appDataLocation = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir dir(appDataLocation);
    if (!dir.exists()) {
        dir.mkpath("."); // ایجاد دایرکتوری در صورت عدم وجود
    }

    QString fileName = appDataLocation + "/" + username + "_music_data.json";
    qDebug() << "JSON file path:" << fileName;
    QFile saveFile(fileName);
    if (!saveFile.open(QIODevice::WriteOnly)) {
        qWarning("Couldn't open save file %s for writing: %s", qPrintable(fileName), qPrintable(saveFile.errorString()));
        QMessageBox::warning(this, "خطا در ذخیره", "امکان ذخیره اطلاعات کاربر وجود ندارد.");
        return;
    }

    saveFile.write(saveDoc.toJson(QJsonDocument::Indented)); // ذخیره با فرمت خواناتر
    saveFile.close();
    qDebug() << "User data saved to:" << fileName;
    // QMessageBox::information(this, "ذخیره موفق", "اطلاعات کاربر با موفقیت ذخیره شد!");
}

void home::loadUserData(const QString& username)
{
    if (username.isEmpty()) {
        qDebug() << "Cannot load data: Username is empty.";
        QMessageBox::warning(this, "خطا در بارگذاری", "نام کاربری وارد نشده است.");
        return;
    }

    QString appDataLocation = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QString fileName = appDataLocation + "/" + username + "_music_data.json";
    QFile loadFile(fileName);

    if (!loadFile.exists()) {
        qDebug() << "No saved data found for user:" << username;
        // QMessageBox::information(this, "بارگذاری", "هیچ اطلاعات ذخیره شده‌ای برای این کاربر پیدا نشد. تنظیمات پیش‌فرض اعمال می‌شود.");
        // می‌توانید اینجا پلی‌لیست‌ها و صف‌های پیش‌فرض را ایجاد کنید
        return;
    }

    if (!loadFile.open(QIODevice::ReadOnly)) {
        qWarning("Couldn't open load file %s for reading: %s", qPrintable(fileName), qPrintable(loadFile.errorString()));
        QMessageBox::warning(this, "خطا در بارگذاری", "امکان بارگذاری اطلاعات کاربر وجود ندارد.");
        return;
    }

    QByteArray savedData = loadFile.readAll();
    QJsonDocument loadDoc(QJsonDocument::fromJson(savedData));

    if (loadDoc.isNull() || !loadDoc.isObject()) {
        qWarning() << "Failed to parse JSON document or it's not an object.";
        QMessageBox::warning(this, "خطا در بارگذاری", "فرمت فایل ذخیره شده نامعتبر است.");
        loadFile.close();
        return;
    }

    QJsonObject userData = loadDoc.object();

    // بارگذاری table_music
    QJsonArray tableArray = userData["music_file_paths"].toArray();
    int cur_row;
    ui->tableMusic->setRowCount(0);
    for (const QJsonValue &filePathValue : tableArray) {
        QString filePath = filePathValue.toString();
        QFileInfo fileInfo(filePath);

        QString size = QString::number(fileInfo.size() / (1024.0 * 1024.0), 'f', 2) + "MB";
        if (size == "0.00MB") continue;
        QString fileName = fileInfo.completeBaseName();
        QString format = fileInfo.suffix().toUpper();

        cur_row = ui->tableMusic->rowCount();
        ui->tableMusic->insertRow(cur_row);
        ui->tableMusic->setItem(cur_row, c_address, new QTableWidgetItem(filePath));
        ui->tableMusic->setItem(cur_row, c_format, new QTableWidgetItem(format));
        ui->tableMusic->setItem(cur_row, c_size, new QTableWidgetItem(size));
        ui->tableMusic->setItem(cur_row, c_address, new QTableWidgetItem(filePath));
        extractMetadata(filePath, cur_row);
    }
    ui->tableMusic->resizeColumnsToContents();

    // بارگذاری پلی‌لیست‌ها
    QJsonArray playlistsArray = userData["playlists"].toArray();
    for (const QJsonValue &playlistValue : playlistsArray) {
        QJsonObject playlistObject = playlistValue.toObject();
        QString playlistName = playlistObject["name"].toString();
        QJsonArray musicFilesArray = playlistObject["musicFiles"].toArray();

        // ایجاد تب پلی‌لیست و QListWidget مربوطه
        creat_list(playlistName); // این تابع باید تب و QListWidget را ایجاد کند و objectName را تنظیم کند
        // پیدا کردن QListWidget که تازه ایجاد شده است
        QWidget* newTabWidget = ui->tab_playlist->widget(ui->tab_playlist->count() - 1);
        QListWidget* currentListWidget = newTabWidget->findChild<QListWidget*>("playlistListWidget");

        if (currentListWidget) {
            // اطمینان از اتصال سیگنال itemDoubleClicked
            disconnect(currentListWidget, &QListWidget::itemDoubleClicked, this, &home::play_list_play);
            connect(currentListWidget, &QListWidget::itemDoubleClicked, this, &home::play_list_play);
            currentListWidget->setItemDelegate(new style_playlistitem(currentListWidget)); // اعمال Delegate

            for (const QJsonValue &filePathValue : musicFilesArray) {
                QString filePath = filePathValue.toString();
                // اضافه کردن آهنگ به پلی‌لیست
                QListWidgetItem* item = new QListWidgetItem();
                bool foundInTable = false;
                for (int i = 0; i < ui->tableMusic->rowCount(); ++i) {
                    // مسیر فایل را از tableMusic با c_address مقایسه می‌کند
                    if (filePath == ui->tableMusic->item(i, c_address)->text()) {
                        QString title = ui->tableMusic->item(i, c_title)->text();
                        QString format = ui->tableMusic->item(i, c_format)->text();
                        QString size = ui->tableMusic->item(i, c_size)->text();
                        QString length = ui->tableMusic->item(i, c_length)->text();

                        item->setText(title);
                        item->setData(Qt::UserRole, format + " :: " + size + ", " + length);
                        item->setData(Qt::UserRole + 1, filePath); // مسیر فایل را در UserRole + 1 ذخیره می‌کند
                        foundInTable = true;
                        break;
                    }
                }
                if (foundInTable) {
                    currentListWidget->addItem(item);
                } else {
                    // اگر فایل در tableMusic پیدا نشد، می‌توانید آن را به صورت "Missing File" یا مشابه اضافه کنید
                    // یا کلاً اضافه نکنید.
                    qWarning() << "Music file not found in tableMusic:" << filePath;
                    delete item; // حذف آیتم اگر استفاده نشود
                }
            }
        } else {
            qWarning() << "Could not find QListWidget in playlist tab:" << playlistName;
        }
    }

    // بارگذاری صف‌های پخش (مشابه پلی‌لیست‌ها)
    QJsonArray queuesArray = userData["queues"].toArray();
    for (const QJsonValue &queueValue : queuesArray) {
        QJsonObject queueObject = queueValue.toObject();
        QString queueName = queueObject["name"].toString();
        QJsonArray musicFilesArray = queueObject["musicFiles"].toArray();

        creat_queue(queueName); // این تابع باید تب و QListWidget را ایجاد کند
        QWidget* newTabWidget = ui->tab_queue->widget(ui->tab_queue->count() - 1);
        QListWidget* currentListWidget = newTabWidget->findChild<QListWidget*>("queueListWidget"); // یا "playlistListWidget"

        if (currentListWidget) {
            disconnect(currentListWidget, &QListWidget::itemDoubleClicked, this, &home::play_queue);
            connect(currentListWidget, &QListWidget::itemDoubleClicked, this, &home::play_queue);
            currentListWidget->setItemDelegate(new style_playlistitem(currentListWidget)); // اعمال Delegate

            for (const QJsonValue &filePathValue : musicFilesArray) {
                QString filePath = filePathValue.toString();
                QListWidgetItem* item = new QListWidgetItem();
                bool foundInTable = false;
                for (int i = 0; i < ui->tableMusic->rowCount(); ++i) {
                    if (filePath == ui->tableMusic->item(i, c_address)->text()) {
                        QString title = ui->tableMusic->item(i, c_title)->text();
                        QString format = ui->tableMusic->item(i, c_format)->text();
                        QString size = ui->tableMusic->item(i, c_size)->text();
                        QString length = ui->tableMusic->item(i, c_length)->text();

                        item->setText(title);
                        item->setData(Qt::UserRole, format + " :: " + size + ", " + length);
                        item->setData(Qt::UserRole + 1, filePath);
                        foundInTable = true;
                        break;
                    }
                }
                if (foundInTable) {
                    currentListWidget->addItem(item);
                } else {
                    qWarning() << "Music file not found in tableMusic (for queue):" << filePath;
                    delete item;
                }
            }
        } else {
            qWarning() << "Could not find QListWidget in queue tab:" << queueName;
        }
    }
    loadFile.close();
    qDebug() << "User data loaded for:" << username;
    // QMessageBox::information(this, "بارگذاری موفق", "اطلاعات کاربر با موفقیت بارگذاری شد!");
}

void home::handlePlayPauseFromNetwork(const QString &songTitle, const QString &action, qint64 pos)
{
    qDebug() << "Network request: handlePlayPauseFromNetwork" << songTitle << action << pos;

    if (!musicNetwork) return;

    isRemoteChange = true;

    int foundRow = -1;
    for (int row = 0; row < ui->tableMusic->rowCount(); ++row) {
        if (ui->tableMusic->item(row, c_title) &&
            ui->tableMusic->item(row, c_title)->text() == songTitle) {
            foundRow = row;
            break;
        }
    }

    if (foundRow != -1) {
        qDebug() << "Song not found in table! Requesting from network:" << songTitle;

        QString filePath = ui->tableMusic->item(foundRow, c_address)->text();

        if (player->source().toLocalFile() != filePath) {
            player->setSource(QUrl::fromLocalFile(filePath));
        }
        player->setPosition(pos);

        if (action == "play") {
            player->play();
        } else if (action == "pause") {
            player->pause();
        } else if (action == "stop") {
            player->stop();
        }
        set_info();
        updatePlayButtonIcon();
    } else {
        QJsonObject msg;
        msg["action"] = "request_file";
        msg["song_title"] = songTitle;
        if (musicNetwork->isServer())
            musicNetwork->broadcastToClients(msg);
        else
            musicNetwork->sendToServer(msg);
        isRemoteChange = false;
        return; // خیلی مهم!
    }

    isRemoteChange = false;
}

void home::on_pushButton_3_clicked()
{
    QString serverIp = ui->IP->text();
    if (serverIp.isEmpty())
        return;
    if (!musicNetwork) {
        musicNetwork = new MusicNetwork(this);

        connect(musicNetwork, &MusicNetwork::fileRequestedFromNetwork,
                this, &home::sendFileToNetwork);

        connect(musicNetwork, &MusicNetwork::fileReceivedFromNetwork,
                this, &home::addReceivedFileToTable);

        // اتصال سیگنال‌های مربوط به کلاینت
        connect(musicNetwork, &MusicNetwork::playPauseFromNetwork,
                this, &home::handlePlayPauseFromNetwork);

        connect(musicNetwork, &MusicNetwork::networkError,
                this, [this](const QString& error) {
                    updateNetworkStatus("Error: " + error);
                    QMessageBox::critical(this, "Connection Error", error);
                });
    }

    // اتصال به سرور با آی‌پی مشخص
    quint16 port = 12345;

    musicNetwork->connectToServer(serverIp, port);
    updateNetworkStatus("Connecting to server at " + serverIp + ":" + QString::number(port));

    // نمایش وضعیت اتصال
    connect(musicNetwork->getClientSocket(), &QTcpSocket::connected, this, [this, serverIp, port]() {
        updateNetworkStatus("Connected to server: " + serverIp + ":" + QString::number(port));
        //QMessageBox::information(this, "Connected", "Connected to server successfully.");
    });

    connect(musicNetwork->getClientSocket(), &QTcpSocket::disconnected, this, [this]() {
        updateNetworkStatus("Disconnected from server.");
        //QMessageBox::warning(this, "Disconnected", "Lost connection to server.");
    });
}
void home::sendNetworkPlaybackState()
{
    if (!musicNetwork || isRemoteChange) return;

    QJsonObject msg;
    QMediaPlayer::PlaybackState state = player->playbackState();

    if (state == QMediaPlayer::PlayingState)
        msg["action"] = "play";
    else if (state == QMediaPlayer::PausedState)
        msg["action"] = "pause";
    else if (state == QMediaPlayer::StoppedState)
        msg["action"] = "stop";
    else
        return; // Unknown state

    msg["song_title"] = ui->title->text();
    msg["position"] = player->position();

    // فرض: musicNetwork->isServer() متدی است که سرور بودن را تشخیص می‌دهد
    if (musicNetwork->isServer())
        musicNetwork->broadcastToClients(msg);
    else
        musicNetwork->sendToServer(msg);
}

void home::updateNetworkStatus(const QString& status)
{

    ui->status->setText(status);

    // نمایش پیام به مدت 3 ثانیه
    QTimer::singleShot(3000, this, [this]() {
        if (musicNetwork && musicNetwork->isConnected()) {
            if (musicNetwork->isServer()) {
                ui->status->setText("Server: Running");
            } else {
                ui->status->setText("Client: Connected");
            }
        } else {
            ui->status->setText("Not Connected");
        }
    });
}

// بهبود تابع‌های مربوط به دکمه‌های سرور و کلاینت
void home::on_pushButton_2_clicked() // Server button
{
    if (!musicNetwork) {
        musicNetwork = new MusicNetwork(this);

        connect(musicNetwork, &MusicNetwork::fileRequestedFromNetwork,
                this, &home::sendFileToNetwork);

        connect(musicNetwork, &MusicNetwork::fileReceivedFromNetwork,
                this, &home::addReceivedFileToTable);
        // اتصال سیگنال‌های شبکه
        connect(musicNetwork, &MusicNetwork::clientConnected,
                this, [this](const QString& addr) {
                    updateNetworkStatus("Client connected: " + addr);
                });

        connect(musicNetwork, &MusicNetwork::clientDisconnected,
                this, [this](const QString& addr) {
                    updateNetworkStatus("Client disconnected: " + addr);
                });

        connect(musicNetwork, &MusicNetwork::networkError,
                this, [this](const QString& error) {
                    updateNetworkStatus("Error: " + error);
                    QMessageBox::warning(this, "Network Error", error);
                });

        connect(musicNetwork, &MusicNetwork::playPauseFromNetwork,
                this, &home::handlePlayPauseFromNetwork);
    }

    // راه‌اندازی سرور
    musicNetwork->startServer(12345);

    // نمایش دیالوگ سرور
    ServerDialog* dlg = new ServerDialog(this);
    dlg->setStatus("Server running on port 12345");
    dlg->setClients(musicNetwork->getConnectedClients());

    // به‌روزرسانی خودکار لیست کلاینت‌ها
    connect(musicNetwork, &MusicNetwork::clientConnected,
            dlg, &ServerDialog::addClient);
    connect(musicNetwork, &MusicNetwork::clientDisconnected,
            dlg, &ServerDialog::removeClient);

    connect(musicNetwork, &MusicNetwork::clientConnected,
            this, &home::sendCurrentPlaylist);


    dlg->exec();
    dlg->deleteLater();
}

void home::sendCurrentPlaylist()
{
    if (!musicNetwork || !musicNetwork->isServer()) return;

    QJsonObject msg;
    msg["action"] = "playlist_sync";

    QJsonArray songs;
    for (int row = 0; row < ui->tableMusic->rowCount(); ++row) {
        QJsonObject song;
        song["title"] = ui->tableMusic->item(row, c_title)->text();
        song["artist"] = ui->tableMusic->item(row, c_artist)->text();
        song["path"] = ui->tableMusic->item(row, c_address)->text();
        songs.append(song);
    }

    msg["songs"] = songs;
    musicNetwork->broadcastToClients(msg);
}

// و این را به سیگنال clientConnected در on_pushButton_2_clicked اضافه کنید:

QImage home::extractCoverArtFromMp3(const QString &filePath) {
    QImage coverQImg;

    QFileInfo fileInfo(filePath);
    if (!fileInfo.exists()) {
        qDebug() << "Error: MP3 file does not exist at path:" << filePath;
        return coverQImg;
    }
    if (!fileInfo.isFile()) {
        qDebug() << "Error: Path is not a file:" << filePath;
        return coverQImg;
    }

    TagLib::MPEG::File audioFile(filePath.toLocal8Bit().constData());

    if (!audioFile.isValid()) {
        qDebug() << "Error: Invalid MP3 file or could not be opened:" << filePath;
        return coverQImg;
    }

    TagLib::ID3v2::Tag *id3v2tag = audioFile.ID3v2Tag();

    if (id3v2tag) {
        TagLib::ID3v2::FrameList frameList = id3v2tag->frameList("APIC");

        if (!frameList.isEmpty()) {
            TagLib::ID3v2::AttachedPictureFrame *coverImg =
                static_cast<TagLib::ID3v2::AttachedPictureFrame *>(frameList.front());

            if (coverImg) {
                coverQImg.loadFromData(
                    reinterpret_cast<const uchar *>(coverImg->picture().data()),
                    coverImg->picture().size()
                    );

                if (!coverQImg.isNull()) {
                    qDebug() << "SUCCESS: Cover art extracted! Dimensions:" << coverQImg.size();
                } else {
                    qDebug() << "WARNING: Image data from TagLib could not be loaded into QImage (possibly unsupported format).";
                }
            } else {
                qDebug() << "WARNING: AttachedPictureFrame found but is invalid.";
            }
        } else {
            qDebug() << "INFO: No 'APIC' (cover art) frame found in ID3v2 tag.";
        }
    } else {
        qDebug() << "INFO: ID3v2 tag not found in the MP3 file. Cover art is usually stored here.";
    }

    return coverQImg;
}

QString home::getLocalIPv4Address()
{
    // لیست همه اینترفیس‌ها و آدرس‌ها را می‌گیریم
    const QList<QNetworkInterface>& allInterfaces = QNetworkInterface::allInterfaces();

    for (const QNetworkInterface& netInterface : allInterfaces) {
        // فیلتر کردن اینترفیس‌هایی که فعال و Up هستند
        if (!(netInterface.flags() & QNetworkInterface::IsUp) ||
            !(netInterface.flags() & QNetworkInterface::IsRunning) ||
            (netInterface.flags() & QNetworkInterface::IsLoopBack))
            continue;

        // گرفتن همه آدرس‌های IP این اینترفیس
        const QList<QNetworkAddressEntry> entries = netInterface.addressEntries();

        for (const QNetworkAddressEntry& entry : entries) {
            QHostAddress ip = entry.ip();

            // فیلتر برای IPv4
            if (ip.protocol() == QAbstractSocket::IPv4Protocol) {
                // اینجا می‌تونی شرط بگذاری که IP متعلق به رنج شبکه هات اسپات باشه
                // مثلاً: 192.168.43.x یا 192.168.x.x یا هر رنج دلخواه
                QString ipStr = ip.toString();

                if (ipStr.startsWith("192.168.43.")) { // مثال برای هات اسپات معمولی اندروید
                    return ipStr;
                }

                // اگر نمی‌خوای شرط داشته باشی، می‌تونی اولین IPv4 فعال رو بازگردونی:
                // return ipStr;
            }
        }
    }

    // اگر IP پیدا نشد، آدرس لوکال را بازگردان (127.0.0.1)
    return QString("127.0.0.1");
}

void home::delete_music_everywhere()
{
    QList<int> rowsToDelete;
    QStringList addressesToDelete;

    // 1. استخراج آدرس آهنگ‌ها از جدول
    QList<QTableWidgetSelectionRange> selectedRanges = ui->tableMusic->selectedRanges();
    for (const QTableWidgetSelectionRange& range : selectedRanges) {
        for (int row = range.topRow(); row <= range.bottomRow(); ++row) {
            QString address = ui->tableMusic->item(row, c_address)->text();
            if (!addressesToDelete.contains(address)) {
                addressesToDelete << address;
                rowsToDelete << row;
            }
        }
    }

    // 2. حذف ردیف‌ها از جدول، از پایین به بالا
    std::sort(rowsToDelete.begin(), rowsToDelete.end(), std::greater<int>());
    for (int row : rowsToDelete) {
        ui->tableMusic->removeRow(row);
    }

    // 3. حذف آیتم‌های مرتبط از پلی‌لیست‌ها
    for (int i = 0; i < ui->tab_playlist->count(); ++i) {
        QWidget* tab = ui->tab_playlist->widget(i);
        if (!tab) continue;

        QListWidget* listWidget = tab->findChild<QListWidget*>();
        if (!listWidget) continue;

        for (int j = listWidget->count() - 1; j >= 0; --j) {
            QListWidgetItem* item = listWidget->item(j);
            QString itemAddress = item->data(Qt::UserRole + 1).toString();
            if (addressesToDelete.contains(itemAddress)) {
                delete listWidget->takeItem(j);
            }
        }
    }

    // 4. حذف آیتم‌ها از صف‌ها و در صورت خالی شدن، حذف تب
    for (int i = ui->tab_queue->count() - 1; i >= 0; --i) {
        QWidget* tab = ui->tab_queue->widget(i);
        if (!tab) continue;

        QListWidget* listWidget = tab->findChild<QListWidget*>();
        if (!listWidget) continue;

        for (int j = listWidget->count() - 1; j >= 0; --j) {
            QListWidgetItem* item = listWidget->item(j);
            QString itemAddress = item->data(Qt::UserRole + 1).toString();
            if (addressesToDelete.contains(itemAddress)) {
                delete listWidget->takeItem(j);
            }
        }

        // اگر لیست خالی شد، تب رو حذف کن
        if (listWidget->count() == 0) {
            ui->tab_queue->removeTab(i);
            tab->deleteLater();  // آزادسازی حافظه
        }
    }
}

void home::on_list_item_right_click(const QPoint& pos)
{
    // مشخص کردن کدوم ویجت فرستنده بوده
    QListWidget* senderList = qobject_cast<QListWidget*>(sender());
    if (!senderList) return;

    // آیتمی که زیر ماوس بوده رو پیدا کن
    QListWidgetItem* item = senderList->itemAt(pos);
    if (!item) return;

    QMenu menu(this);
    QAction* deleteAction = menu.addAction("Remove from list");

    QAction* selectedAction = menu.exec(senderList->viewport()->mapToGlobal(pos));
    if (selectedAction == deleteAction) {
        delete senderList->takeItem(senderList->row(item));

        // بررسی خالی بودن لیست و حذف تب فقط در صف
        QWidget* parentTab = senderList->parentWidget();  // tab widget page
        int tabIndex = ui->tab_queue->indexOf(parentTab);

        if (tabIndex != -1 && senderList->count() == 0) {
            ui->tab_queue->removeTab(tabIndex);
            parentTab->deleteLater();  // پاک کردن ویجت از حافظه
        }
    }
}

void home::on_queue_tab_right_click(const QPoint& pos)
{
    QTabBar* tabBar = ui->tab_queue->tabBar();
    int index = tabBar->tabAt(pos);
    if (index < 0) return;

    QMenu menu(this);
    QAction* deleteTabAction = menu.addAction("Delete Queue");

    QAction* selectedAction = menu.exec(tabBar->mapToGlobal(pos));
    if (selectedAction == deleteTabAction) {
        QWidget* tab = ui->tab_queue->widget(index);
        ui->tab_queue->removeTab(index);
        tab->deleteLater();
    }
}

void home::on_playlist_tab_right_click(const QPoint& pos)
{
    QTabBar* tabBar = ui->tab_playlist->tabBar();
    int index = tabBar->tabAt(pos);
    if (index < 0) return;

    QMenu menu(this);
    QAction* deleteTabAction = menu.addAction("Delete Playlist");

    QAction* selectedAction = menu.exec(tabBar->mapToGlobal(pos));
    if (selectedAction == deleteTabAction) {
        QWidget* tab = ui->tab_playlist->widget(index);
        ui->tab_playlist->removeTab(index);
        tab->deleteLater();
    }
}

void home::sendFileToNetwork(const QString& songTitle, QTcpSocket* socket)
{
    for (int i = 0; i < ui->tableMusic->rowCount(); ++i) {
        QString title = ui->tableMusic->item(i, c_title)->text();
        if (title == songTitle) {
            QString filePath = ui->tableMusic->item(i, c_address)->text();
            QFile file(filePath);
            if (!file.open(QIODevice::ReadOnly)) {
                qWarning() << "Cannot open file:" << filePath;
                break; // پایین ادامه دهد تا پیام خطا بفرستد
            }

            QByteArray fileData = file.readAll();
            QFileInfo fi(filePath);

            QJsonObject header;
            header["action"] = "send_file";
            header["song_title"] = songTitle;
            header["file_name"] = fi.fileName();
            header["file_size"] = fileData.size();

            socket->write(QJsonDocument(header).toJson(QJsonDocument::Compact) + "\n");
            socket->write(fileData);
            return;
        }
    }

    // اگر به اینجا رسیدیم یعنی آهنگ پیدا نشد
    QJsonObject errorMsg;
    errorMsg["action"] = "file_not_found";
    errorMsg["song_title"] = songTitle;
    socket->write(QJsonDocument(errorMsg).toJson(QJsonDocument::Compact) + "\n");

    qDebug() << "Song not found to send:" << songTitle;
}

void home::addReceivedFileToTable(const QString& songTitle, const QString& fileName, const QByteArray& fileData)
{
    if (songTitle.isEmpty() || fileName.isEmpty() || fileData.isEmpty()) {
        qWarning() << "Invalid file received. Skipping.";
        return;
    }

    // تعیین مسیر دایرکتوری Music
    QString musicDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/Music";
    QDir dir(musicDir);

    // بررسی و ایجاد دایرکتوری Music در صورت عدم وجود
    if (!dir.exists()) {
        bool created = dir.mkpath(".");
        if (!created) {
            qWarning() << "Failed to create Music directory:" << musicDir;
            QMessageBox::warning(this, "خطا", "امکان ایجاد پوشه Music وجود ندارد: " + musicDir);
            return;
        }
        qDebug() << "Music directory created at:" << musicDir;
    }

    // ذخیره فایل
    QString savePath = musicDir + "/" + fileName;
    QFile file(savePath);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning() << "Cannot open file for writing:" << savePath;
        QMessageBox::warning(this, "خطا", "امکان ذخیره فایل وجود ندارد: " + savePath);
        return;
    }
    file.write(fileData);
    file.close();

    // بررسی وجود فایل پس از ذخیره
    if (!QFile::exists(savePath)) {
        qWarning() << "Saved file not found:" << savePath;
        QMessageBox::warning(this, "خطا", "فایل ذخیره‌شده پیدا نشد: " + savePath);
        return;
    }

    // افزودن به جدول و استخراج متادیتا
    int row = ui->tableMusic->rowCount();
    ui->tableMusic->insertRow(row);
    ui->tableMusic->setItem(row, c_address, new QTableWidgetItem(savePath));
    ui->tableMusic->setItem(row, c_title, new QTableWidgetItem(songTitle));

    // استخراج متادیتا
    extractMetadata(savePath, row);

    // تنظیم سایر ستون‌ها
    QFileInfo fileInfo(savePath);
    QString format = fileInfo.suffix().toUpper();
    QString size = QString::number(fileInfo.size() / (1024.0 * 1024.0), 'f', 2) + "MB";
    ui->tableMusic->setItem(row, c_format, new QTableWidgetItem(format));
    ui->tableMusic->setItem(row, c_size, new QTableWidgetItem(size));

    ui->tableMusic->resizeColumnsToContents();
    qDebug() << "File added to table:" << savePath << ", Size:" << fileData.size();

    playMusic(savePath);
}

void home::onSourceChanged(const QUrl &media)
{
    // 1. ذخیره موقعیت اسکرول‌بار افقی برای جدول اصلی
    int tableHorizontalScrollPos = ui->tableMusic->horizontalScrollBar()->value();

    // 2. پاک کردن تمام انتخاب‌ها در جدول اصلی
    ui->tableMusic->clearSelection();

    // 3. پاک کردن انتخاب‌ها در تمام پلی‌لیست‌ها
    for (int i = 0; i < ui->tab_playlist->count(); ++i) {
        QWidget* tab = ui->tab_playlist->widget(i);
        if (tab) {
            QListWidget* list = tab->findChild<QListWidget*>();
            if (list) {
                list->clearSelection();
            }
        }
    }

    // 4. پاک کردن انتخاب‌ها در تمام صف‌ها
    for (int i = 0; i < ui->tab_queue->count(); ++i) {
        QWidget* tab = ui->tab_queue->widget(i);
        if (tab) {
            QListWidget* list = tab->findChild<QListWidget*>();
            if (list) {
                list->clearSelection();
            }
        }
    }

    // 5. انتخاب آیتم جدید بر اساس حالت
    QString filePath = media.toLocalFile();
    if (filePath.isEmpty()) {
        qDebug() << "No local file path in media source:" << media.toString();
        // بازگرداندن موقعیت اسکرول‌بار افقی جدول
        ui->tableMusic->horizontalScrollBar()->setValue(tableHorizontalScrollPos);
        return;
    }

    if (is_list && listWidget && tabWidget) {
        // حالت پلی‌لیست: آیتم را در listWidget انتخاب کنید
        for (int i = 0; i < listWidget->count(); ++i) {
            QListWidgetItem* item = listWidget->item(i);
            if (item && item->data(Qt::UserRole + 1).toString() == filePath) {
                listWidget->setCurrentItem(item);
                // تغییر تب به پلی‌لیست مربوطه
                int tabIndex = ui->tab_playlist->indexOf(tabWidget);
                if (tabIndex != -1) {
                    ui->tab_playlist->setCurrentIndex(tabIndex);
                }
                break;
            }
        }
    } else if (is_queue && listWidget && tabWidget) {
        // حالت صف: آیتم را در listWidget انتخاب کنید
        for (int i = 0; i < listWidget->count(); ++i) {
            QListWidgetItem* item = listWidget->item(i);
            if (item && item->data(Qt::UserRole + 1).toString() == filePath) {
                listWidget->setCurrentItem(item);
                // تغییر تب به صف مربوطه
                int tabIndex = ui->tab_queue->indexOf(tabWidget);
                if (tabIndex != -1) {
                    ui->tab_queue->setCurrentIndex(tabIndex);
                }
                break;
            }
        }
    } else {
        // حالت جدول اصلی (table Mec tableMusic): ردیف را انتخاب کنید
        for (int i = 0; i < ui->tableMusic->rowCount(); ++i) {
            if (ui->tableMusic->item(i, c_address) && ui->tableMusic->item(i, c_address)->text() == filePath) {
                ui->tableMusic->setCurrentCell(i, c_address);
                break;
            }
        }
    }

    // 6. بازگرداندن موقعیت اسکرول‌بار افقی جدول
    ui->tableMusic->horizontalScrollBar()->setValue(tableHorizontalScrollPos);

    qDebug() << "Media source changed to:" << media.toString() << ", horizontal scroll position preserved.";
}
