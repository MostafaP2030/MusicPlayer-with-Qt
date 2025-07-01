#include "info.h"
#include "qjsonobject.h"
#include "ui_info.h"

#include <QJsonParseError>
#include <QMessageBox>
#include <QStandardPaths>

Info::Info(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::Info)
{
    ui->setupUi(this);

    ui->Username->setEnabled(false);
    ui->Name->setEnabled(false);
    ui->Email->setEnabled(false);
}

Info::~Info()
{
    delete ui;
}

QString Info::twoWayDecrypt(const QString& input) {
    return QString(QByteArray::fromBase64(input.toUtf8()));
}

QString Info::twoWayEncrypt(const QString& input) {
    return QString(input.toUtf8().toBase64());
}

void Info::set_info(User& u)
{
    Username = twoWayDecrypt(u.get_user_name());
    user = &u;

    ui->Username->setText(twoWayDecrypt(u.get_user_name()));
    ui->Name->setText(twoWayDecrypt(u.get_name()));
    ui->Email->setText(twoWayDecrypt(u.get_email()));
}

void Info::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    QPixmap background(":/JukeBox/Icon/background.jpg");
    painter.drawPixmap(this->rect(), background);
}

bool Info::Update_User()
{
    if (Username != ui->Username->text()){
        if (isUsernameTaken(ui->Username->text())){
            ui->errUsername->setText("نام کاربری تکراری است");
            return false;
        }
        else{
            updateUsernameInsideJsonFile(twoWayEncrypt(Username), twoWayEncrypt(ui->Username->text()));
        }
    }


    QFile inputFile("users.txt");
    QFile tempFile("users_temp.txt");
    bool updated = false;

    if (!inputFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qDebug() << "inputFile for edit not open";
        return false;
    }
    if (!tempFile.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        inputFile.close();
        qDebug() << "tempFile for edit not open";
        return false;
    }

    QTextStream in(&inputFile);
    QTextStream out(&tempFile);

    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();
        QStringList fields = line.split(",");
        for (QString &field : fields) field = field.trimmed();

        if (fields.size() >= 4 && fields[0] == twoWayEncrypt(Username)){
            fields[0] = twoWayEncrypt(ui->Username->text());
            fields[1] = twoWayEncrypt(ui->Name->text());
            fields[3] = twoWayEncrypt(ui->Email->text());
            updated = true;
        }
        out << fields.join(",") << "\n";
    }

    inputFile.close();
    tempFile.close();

    if (updated) {
        // Replace original file with updated temp file
        if (!QFile::remove("users.txt") || !QFile::rename("users_temp.txt", "users.txt")) {
            QMessageBox::critical(this, "Error", "Could not update users file");
            return false;
        }
    } else {
        QFile::remove("users_temp.txt");
    }

    return updated;
}

void Info::on_OK_clicked()
{
    ui->errUsername->setText("");
    ui->errEmail->setText("");
    ui->errName->setText("");

    if (ui->Username->text().isEmpty()){
        ui->errUsername->setText("نام کاربری نباید خالی باشد");
        ui->Username->setFocus();
        return;
    }
    if (ui->Name->text().isEmpty()){
        ui->errName->setText("نام نباید خالی باشد");
        ui->Name->setFocus();
        return;
    }
    if (ui->Email->text().isEmpty()){
        ui->errEmail->setText("ایمیل نباید خالی باشد");
        ui->Email->setFocus();
        return;
    }
    if (Update_User()){
        user->set_user_name(twoWayEncrypt(ui->Username->text()));
        user->set_name(twoWayEncrypt(ui->Name->text()));
        user->set_email(twoWayEncrypt(ui->Email->text()));

        close();
    }

}

void Info::on_return_2_clicked()
{
    close();
}

void Info::on_edit_clicked()
{
    ui->Username->setEnabled(true);
    ui->Name->setEnabled(true);
    ui->Email->setEnabled(true);
    ui->Username->setFocus();
}

bool Info::isUsernameTaken(const QString& username) {
    QFile file("users.txt");
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }

    QTextStream in(&file);
    QString encryptedUsername = twoWayEncrypt(username);
    while (!in.atEnd()) {
        QString line = in.readLine();
        QStringList parts = line.split(",");
        if (parts.size() >= 1 && parts[0] == encryptedUsername) {
            return true;
        }
    }
    return false;
}


void Info::on_Username_returnPressed()
{
    ui->Name->setFocus();
}


void Info::on_Name_returnPressed()
{
    ui->Email->setFocus();
}


void Info::on_Email_returnPressed(){
    ui->OK->animateClick();
}

bool Info::updateUsernameInsideJsonFile(const QString& username, const QString& newUsername)
{
    QString appDataLocation = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QString oldFilePath = appDataLocation + "/" + username + "_music_data.json";
    QString newFilePath = appDataLocation + "/" + newUsername + "_music_data.json";

    QFile file(oldFilePath);
    if (!file.exists()) {
        return false;
    }

    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::critical(this, "خطا", "امکان باز کردن فایل برای خواندن وجود ندارد.");
        return false;
    }

    QByteArray jsonData = file.readAll();
    file.close();

    QJsonParseError error;
    QJsonDocument doc = QJsonDocument::fromJson(jsonData, &error);

    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        QMessageBox::critical(this, "خطا", "فایل داده نامعتبر است.");
        return false;
    }

    QJsonObject obj = doc.object();
    obj["username"] = newUsername;  // تغییر مقدار username
    doc.setObject(obj);

    // نوشتن در فایل جدید
    QFile newFile(newFilePath);
    if (!newFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::critical(this, "خطا", "امکان ذخیره فایل جدید وجود ندارد.");
        return false;
    }

    newFile.write(doc.toJson(QJsonDocument::Indented));
    newFile.close();

    // حذف فایل قدیمی
    QFile::remove(oldFilePath);

    // QMessageBox::information(this, "تغییر موفق", "نام کاربری و فایل اطلاعات با موفقیت تغییر یافت.");
    return true;
}
