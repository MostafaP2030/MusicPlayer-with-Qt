#ifndef FORGET_H
#define FORGET_H

#include <QMessageBox>
#include <QFile>
#include "login.h"
#include <QPainter>

namespace Ui {
class Forget;
}

class Forget : public QWidget
{
    Q_OBJECT

public:
    explicit Forget(QWidget *parent = nullptr);
    ~Forget();

protected:
    void paintEvent(QPaintEvent *event) override;

private slots:

    void on_OK_clicked();

    void on_Cancel_clicked();

    void on_username_returnPressed();

    void on_email_returnPressed();

    void on_password_returnPressed();

private:
    Ui::Forget *ui;
    bool checkCredentials(const QString &user_name, const QString &email, const QString &pass);
    std::string hashPassword(QString &password);
    QString twoWayEncrypt(const QString &input);
};

#endif // FORGET_H
