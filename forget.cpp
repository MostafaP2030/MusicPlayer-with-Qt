#include "forget.h"
#include "ui_forget.h"

Forget::Forget(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::Forget)
{
    ui->setupUi(this);
    ui->username->setFocus();
}

Forget::~Forget()
{
    delete ui;
}
void Forget::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    QPixmap background(":/JukeBox/Icon/forgetPassword.jpg"); // یا مسیر مستقیم مثل "C:/path/to/image.jpg"
    painter.drawPixmap(rect(), background); // تصویر را فیت با ویجت می‌کند
}

QString Forget::twoWayEncrypt(const QString& input) {
    return QString(input.toUtf8().toBase64());
}

bool Forget::checkCredentials(const QString &user_name, const QString &email, const QString &pass)
{
    QFile inputFile("users.txt");
    QFile tempFile("users_temp.txt");
    bool updated = false;
    bool hasUser = false;

    if (!inputFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }
    if (!tempFile.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        inputFile.close();
        return false;
    }

    QTextStream in(&inputFile);
    QTextStream out(&tempFile);

    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();
        QStringList fields = line.split(",");
        for (QString &field : fields) field = field.trimmed();
        //qDebug() << "Comparing:" << fields[0] << user_name << fields[3] << email;

        if (fields.size() >= 4 && fields[0] == user_name){
            if (fields[3] == email){
                fields[2] = pass; // Update password
                updated = true;
            }
            else{
                ui->errForEmail->setText("ایمیل با نام کاربری مطابقت ندارد");
                ui->email->setFocus();
            }
            hasUser = true;
        }
        out << fields.join(",") << "\n";
    }
    if (!hasUser){
        ui->errForUser->setText("نام کاربری یافت نشد");
        ui->username->setFocus();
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

std::string Forget::hashPassword(QString& password) {
    std::hash<std::string> hasher;
    std::string pwd = password.toStdString();
    size_t hash = hasher(pwd);
    return std::to_string(hash);
}

void Forget::on_OK_clicked()
{
    ui->errForUser->setText("");
    ui->errForEmail->setText("");
    ui->errForPass->setText("");

    bool isOk = true;
    QString user_name = ui->username->text();
    QString email = ui->email->text();
    QString rawPassword = ui->password->text();

    if (rawPassword.isEmpty()){
        isOk = false;
        ui->errForPass->setText("پسورد نباید خالی باشد");
        ui->password->setFocus();
    }
    if (email.isEmpty()){
        isOk = false;
        ui->errForEmail->setText("ایمیل نباید خالی باشد");
        ui->email->setFocus();
    }
    if (user_name.isEmpty()){
        isOk = false;
        ui->errForUser->setText("نام کاربری نباید خالی باشد");
        ui->username->setFocus();
    }

    if (!isOk)  return;
    std::string hashedPasswordStd = hashPassword(rawPassword);
    QString hashedPassword = QString::fromStdString(hashedPasswordStd);

    QString encodedUserName = twoWayEncrypt(user_name);
    QString encodedEmail = twoWayEncrypt(email);


    if (checkCredentials(encodedUserName, encodedEmail, hashedPassword)){
        QMessageBox::information(this, "Success", "password changed successfully!");
        this->close();
    }
}


void Forget::on_Cancel_clicked()
{
    this->close();
}


void Forget::on_username_returnPressed()
{
    ui->email->setFocus();
}


void Forget::on_email_returnPressed()
{
    ui->password->setFocus();
}


void Forget::on_password_returnPressed()
{
    ui->OK->animateClick();
}

